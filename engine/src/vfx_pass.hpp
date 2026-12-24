#pragma once
#include "math_types.hpp"
#include "vk_loader.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace aether {

struct VfxSettings {
    // Volumetric Fog / God Rays (half-res compute)
    bool fogEnabled       = false;
    float fogDensity      = 0.018f;
    float fogAnisotropy   = 0.68f;   // Henyey-Greenstein g
    int fogSteps          = 12;      // 8..16 ray-march steps
    float fogIntensity    = 0.75f;
    // Rasterized Billboard Particles (dust / sparks / smoke)
    bool particlesEnabled = true;
    int particleCount     = 96;      // 0..256
    float particleSize    = 0.045f;
    float particleOpacity = 0.72f;
};

struct alignas(16) GpuParticle {
    Vec4 pos_size;    // xyz = world pos, w = radius
    Vec4 color_alpha; // rgb = HDR color, w = alpha
};
static_assert(sizeof(GpuParticle) == 32, "GpuParticle must be 32 bytes");

struct alignas(16) VfxPushConsts {
    Mat4 viewProj;
    Vec4 camRight_aspect;
    Vec4 camUp_time;
    Vec4 screenSize_pad; // xy = targetW, targetH, z = depthW, w = depthH
};

// Lightweight Vulkan Rasterization Billboard Particle Pass (runs BEFORE tone mapping!)
// Reads gDepth for soft occlusion and writes 0.85 to gReactiveMask for DLSS RR stability.
class VfxPass {
public:
    static constexpr uint32_t MAX_PARTICLES = 256;

    VkApi* vk = nullptr;
    VkPhysicalDevice physDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;

    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout descLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet descSet = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;

    VkFramebuffer fbHdrOut = VK_NULL_HANDLE;
    VkFramebuffer fbHdrIn  = VK_NULL_HANDLE;
    uint32_t fbOutW = 0, fbOutH = 0;
    uint32_t fbInW = 0, fbInH = 0;

    VkBuffer particleBuf = VK_NULL_HANDLE;
    VkDeviceMemory particleMem = VK_NULL_HANDLE;
    void* particleMapped = nullptr;

    struct SeedParticle {
        Vec3 basePos;
        Vec3 drift;
        float phase;
        float sizeScale;
        int kind; // 0=dust mote, 1=warm spark, 2=soft mist
    };
    std::vector<SeedParticle> seeds;

    uint32_t findMem(uint32_t bits, VkMemoryPropertyFlags props) const {
        VkPhysicalDeviceMemoryProperties mp{};
        vk->vkGetPhysicalDeviceMemoryProperties(physDevice, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
        }
        return 0;
    }

    bool init(VkApi* api, VkPhysicalDevice phys, VkDevice dev, const std::string& shaderDir) {
        vk = api; physDevice = phys; device = dev;
        if (!vk->vkCreateGraphicsPipelines || !vk->vkCreateRenderPass) return false;

        // Deterministic seed particles floating under skylights & pool atrium oculus
        seeds.resize(MAX_PARTICLES);
        uint32_t rng = 0xA37E4123u;
        auto rf = [&]() {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return float(rng & 0x00FFFFFFu) / 16777216.0f;
        };
        for (uint32_t i = 0; i < MAX_PARTICLES; ++i) {
            SeedParticle sp{};
            bool inPoolAtrium = (i % 3 == 0);
            if (inPoolAtrium) {
                sp.basePos = Vec3(-21.0f + (rf() - 0.5f) * 8.0f, 0.8f + rf() * 6.0f, (rf() - 0.5f) * 8.0f);
            } else {
                sp.basePos = Vec3((rf() - 0.5f) * 16.0f, 0.7f + rf() * 6.5f, (rf() - 0.5f) * 18.0f);
            }
            sp.drift = Vec3((rf() - 0.5f) * 0.35f, 0.08f + rf() * 0.22f, (rf() - 0.5f) * 0.35f);
            sp.phase = rf() * 6.2831853f;
            sp.sizeScale = 0.65f + rf() * 1.15f;
            sp.kind = (i % 9 == 0) ? 1 : ((i % 7 == 0) ? 2 : 0);
            seeds[i] = sp;
        }

        // Host-visible particle SSBO
        VkDeviceSize bufSize = sizeof(GpuParticle) * MAX_PARTICLES;
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = bufSize;
        bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vk->vkCreateBuffer(device, &bci, nullptr, &particleBuf) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{};
        vk->vkGetBufferMemoryRequirements(device, particleBuf, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = findMem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vk->vkAllocateMemory(device, &ai, nullptr, &particleMem);
        vk->vkBindBufferMemory(device, particleBuf, particleMem, 0);
        vk->vkMapMemory(device, particleMem, 0, bufSize, 0, &particleMapped);

        // RenderPass (RGBA16F HDR target, loadOp = LOAD, preserves path-traced HDR)
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att.finalLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sp{};
        sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sp.colorAttachmentCount = 1;
        sp.pColorAttachments = &ref;

        VkRenderPassCreateInfo rpci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sp;
        if (vk->vkCreateRenderPass(device, &rpci, nullptr, &renderPass) != VK_SUCCESS) return false;

        // Descriptors: 0=ParticleSSBO (vert), 1=gDepth (frag storage image), 2=gReactiveMask (frag storage image)
        VkDescriptorSetLayoutBinding binds[3] = {
            {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}
        };
        VkDescriptorSetLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dlci.bindingCount = 3;
        dlci.pBindings = binds;
        vk->vkCreateDescriptorSetLayout(device, &dlci, nullptr, &descLayout);

        VkPushConstantRange pcr{};
        pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pcr.offset = 0;
        pcr.size = sizeof(VfxPushConsts);

        VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &descLayout;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        vk->vkCreatePipelineLayout(device, &plci, nullptr, &pipeLayout);

        VkDescriptorPoolSize psizes[2] = {
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1},
            {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  2}
        };
        VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpci.maxSets = 1;
        dpci.poolSizeCount = 2;
        dpci.pPoolSizes = psizes;
        vk->vkCreateDescriptorPool(device, &dpci, nullptr, &descPool);

        VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dsai.descriptorPool = descPool;
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts = &descLayout;
        vk->vkAllocateDescriptorSets(device, &dsai, &descSet);

        return loadShaders(shaderDir);
    }

    bool loadShaders(const std::string& shaderDir) {
        auto loadMod = [&](const std::string& path) -> VkShaderModule {
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (!f.is_open()) return VK_NULL_HANDLE;
            size_t sz = size_t(f.tellg());
            f.seekg(0);
            std::vector<uint32_t> code((sz + 3) / 4);
            f.read(reinterpret_cast<char*>(code.data()), std::streamsize(sz));
            VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            ci.codeSize = sz;
            ci.pCode = code.data();
            VkShaderModule mod = VK_NULL_HANDLE;
            vk->vkCreateShaderModule(device, &ci, nullptr, &mod);
            return mod;
        };

        VkShaderModule vs = loadMod(shaderDir + "/particle.vert.spv");
        VkShaderModule fs = loadMod(shaderDir + "/particle.frag.spv");
        if (!vs || !fs) {
            if (vs) vk->vkDestroyShaderModule(device, vs, nullptr);
            if (fs) vk->vkDestroyShaderModule(device, fs, nullptr);
            return false;
        }

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState cba{};
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dynStates;

        VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &ds;
        pci.layout = pipeLayout;
        pci.renderPass = renderPass;
        pci.subpass = 0;

        VkPipeline newPipe = VK_NULL_HANDLE;
        VkResult r = vk->vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pci, nullptr, &newPipe);
        vk->vkDestroyShaderModule(device, vs, nullptr);
        vk->vkDestroyShaderModule(device, fs, nullptr);
        if (r != VK_SUCCESS) return false;
        if (pipeline) vk->vkDestroyPipeline(device, pipeline, nullptr);
        pipeline = newPipe;
        return true;
    }

    void updateResources(VkImageView hdrOutView, uint32_t outW, uint32_t outH,
                         VkImageView hdrInView,  uint32_t inW,  uint32_t inH,
                         VkImageView depthView,  VkImageView reactView) {
        if (!renderPass) return;
        if (fbHdrOut) { vk->vkDestroyFramebuffer(device, fbHdrOut, nullptr); fbHdrOut = VK_NULL_HANDLE; }
        if (fbHdrIn)  { vk->vkDestroyFramebuffer(device, fbHdrIn, nullptr);  fbHdrIn  = VK_NULL_HANDLE; }

        auto mkFb = [&](VkImageView v, uint32_t w, uint32_t h) {
            VkFramebufferCreateInfo fbi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fbi.renderPass = renderPass;
            fbi.attachmentCount = 1;
            fbi.pAttachments = &v;
            fbi.width = w;
            fbi.height = h;
            fbi.layers = 1;
            VkFramebuffer fb = VK_NULL_HANDLE;
            vk->vkCreateFramebuffer(device, &fbi, nullptr, &fb);
            return fb;
        };
        fbHdrOut = mkFb(hdrOutView, outW, outH); fbOutW = outW; fbOutH = outH;
        fbHdrIn  = mkFb(hdrInView,  inW,  inH);  fbInW  = inW;  fbInH  = inH;

        VkDescriptorBufferInfo bInfo{particleBuf, 0, sizeof(GpuParticle) * MAX_PARTICLES};
        VkDescriptorImageInfo dInfo{VK_NULL_HANDLE, depthView, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo rInfo{VK_NULL_HANDLE, reactView, VK_IMAGE_LAYOUT_GENERAL};

        VkWriteDescriptorSet writes[3]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = descSet; writes[0].dstBinding = 0; writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[0].pBufferInfo = &bInfo;

        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = descSet; writes[1].dstBinding = 1; writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; writes[1].pImageInfo = &dInfo;

        writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[2].dstSet = descSet; writes[2].dstBinding = 2; writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; writes[2].pImageInfo = &rInfo;

        vk->vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);
    }

    void updateParticles(float time, const VfxSettings& cfg) {
        if (!particleMapped) return;
        auto* dst = static_cast<GpuParticle*>(particleMapped);
        int cnt = std::clamp(cfg.particleCount, 0, int(MAX_PARTICLES));
        for (int i = 0; i < cnt; ++i) {
            const auto& s = seeds[i];
            Vec3 p = s.basePos;
            p.x += std::sin(time * 0.45f + s.phase) * 0.55f + s.drift.x * std::sin(time * 0.25f);
            p.y = 0.6f + std::fmod(s.basePos.y + time * s.drift.y, 6.8f);
            p.z += std::cos(time * 0.38f + s.phase * 1.3f) * 0.55f;

            float sz = cfg.particleSize * s.sizeScale;
            Vec3 col(1.35f, 1.28f, 1.15f); // sunlit dust mote
            float alpha = cfg.particleOpacity * 0.55f;
            if (s.kind == 1) { // warm spark
                col = Vec3(3.2f, 1.65f, 0.55f);
                sz *= 0.65f;
                alpha = cfg.particleOpacity * 0.90f;
            } else if (s.kind == 2) { // soft mist/smoke wisp
                col = Vec3(0.85f, 0.92f, 1.0f);
                sz *= 3.5f;
                alpha = cfg.particleOpacity * 0.20f;
            }
            dst[i].pos_size = Vec4(p, sz);
            dst[i].color_alpha = Vec4(col, alpha);
        }
    }

    void recordDraw(VkCommandBuffer cmd, bool useHdrOut, const Mat4& viewProj,
                    const Vec3& camRight, const Vec3& camUp, float time,
                    uint32_t depthW, uint32_t depthH, const VfxSettings& cfg) {
        if (!pipeline || !cfg.particlesEnabled || cfg.particleCount <= 0) return;
        VkFramebuffer fb = useHdrOut ? fbHdrOut : fbHdrIn;
        uint32_t tw = useHdrOut ? fbOutW : fbInW;
        uint32_t th = useHdrOut ? fbOutH : fbInH;
        if (!fb || tw == 0 || th == 0) return;

        VkRenderPassBeginInfo rpbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rpbi.renderPass = renderPass;
        rpbi.framebuffer = fb;
        rpbi.renderArea.offset = {0, 0};
        rpbi.renderArea.extent = {tw, th};
        vk->vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

        vk->vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vk->vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout, 0, 1, &descSet, 0, nullptr);

        VkViewport vp{0.0f, 0.0f, float(tw), float(th), 0.0f, 1.0f};
        VkRect2D sc{{0, 0}, {tw, th}};
        vk->vkCmdSetViewport(cmd, 0, 1, &vp);
        vk->vkCmdSetScissor(cmd, 0, 1, &sc);

        VfxPushConsts pc{};
        pc.viewProj = viewProj;
        pc.camRight_aspect = Vec4(camRight, float(tw) / float(th));
        pc.camUp_time = Vec4(camUp, time);
        pc.screenSize_pad = Vec4(float(tw), float(th), float(depthW), float(depthH));
        vk->vkCmdPushConstants(cmd, pipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(VfxPushConsts), &pc);

        uint32_t count = uint32_t(std::clamp(cfg.particleCount, 0, int(MAX_PARTICLES)));
        vk->vkCmdDraw(cmd, 6, count, 0, 0);
        vk->vkCmdEndRenderPass(cmd);
    }

    void shutdown() {
        if (!vk || !device) return;
        if (fbHdrOut) { vk->vkDestroyFramebuffer(device, fbHdrOut, nullptr); fbHdrOut = VK_NULL_HANDLE; }
        if (fbHdrIn)  { vk->vkDestroyFramebuffer(device, fbHdrIn, nullptr);  fbHdrIn  = VK_NULL_HANDLE; }
        if (pipeline) { vk->vkDestroyPipeline(device, pipeline, nullptr); pipeline = VK_NULL_HANDLE; }
        if (descPool) { vk->vkDestroyDescriptorPool(device, descPool, nullptr); descPool = VK_NULL_HANDLE; }
        if (pipeLayout) { vk->vkDestroyPipelineLayout(device, pipeLayout, nullptr); pipeLayout = VK_NULL_HANDLE; }
        if (descLayout) { vk->vkDestroyDescriptorSetLayout(device, descLayout, nullptr); descLayout = VK_NULL_HANDLE; }
        if (renderPass) { vk->vkDestroyRenderPass(device, renderPass, nullptr); renderPass = VK_NULL_HANDLE; }
        if (particleMapped) { vk->vkUnmapMemory(device, particleMem); particleMapped = nullptr; }
        if (particleBuf) { vk->vkDestroyBuffer(device, particleBuf, nullptr); particleBuf = VK_NULL_HANDLE; }
        if (particleMem) { vk->vkFreeMemory(device, particleMem, nullptr); particleMem = VK_NULL_HANDLE; }
    }
};

} // namespace aether
