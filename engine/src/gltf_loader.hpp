#pragma once
#include "math_types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#ifndef CGLTF_IMPLEMENTATION
  #define CGLTF_IMPLEMENTATION
#endif
#include "cgltf.h"

namespace aether {

// Per-vertex attributes for cgltf (.glb/.gltf) meshes loaded into hardware BLAS/TLAS
struct alignas(16) RtMeshVertexAttr {
    Vec4 normal_u;   // xyz = smooth normal, w = texcoord.u
    Vec4 tangent_v;  // xyz = tangent, w = texcoord.v (handedness encoded in sign or +1)
};
static_assert(sizeof(RtMeshVertexAttr) == 32, "RtMeshVertexAttr must be 32 bytes");


struct SkinJoint {
    std::string name;
    int parentIndex = -1;
    float inverseBindMatrix[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    Vec3 bindTranslation{0.0f, 0.0f, 0.0f};
    Vec4 bindRotation{0.0f, 0.0f, 0.0f, 1.0f};
    Vec3 bindScale{1.0f, 1.0f, 1.0f};
};

struct SkinData {
    std::string name;
    std::vector<SkinJoint> joints;
    bool valid() const { return !joints.empty(); }
};

struct AnimSamplerTrack {
    int jointIndex = -1;
    std::string path; // "translation", "rotation", "scale"
    std::vector<float> times;
    std::vector<Vec4> values; // xyz for T/S, xyzw for R
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;
    std::vector<AnimSamplerTrack> tracks;
};

struct LoadedGltfMesh {
    std::string path;
    std::vector<float> positions;       // 3 floats per vertex
    std::vector<uint32_t> indices;      // 3 uint32 per triangle
    std::vector<Vec4> triNormals;       // 3 Vec4 per triangle (legacy fast normal buffer)
    std::vector<RtMeshVertexAttr> triAttrs; // 3 RtMeshVertexAttr per triangle (normal+uv+tangent)
    std::vector<uint32_t> joints0;          // 4 uint32 joint indices per vertex (JOINTS_0)
    std::vector<float> weights0;            // 4 float bone weights per vertex (WEIGHTS_0)
    SkinData skin;
    std::vector<AnimationClip> animations;
    float alphaCutoff = 0.0f;           // > 0.0 enables alpha-test cutout in rayQueryProceedEXT
    std::string albedoTexUri;
    std::string normalTexUri;
    std::string roughTexUri;
    uint32_t triCount() const { return uint32_t(indices.size() / 3); }
    uint32_t vertCount() const { return uint32_t(positions.size() / 3); }
};

class GltfLoader {
public:
    static bool load(const std::string& filePath, LoadedGltfMesh& out) {
        out = LoadedGltfMesh{};
        out.path = filePath;

        cgltf_options options{};
        cgltf_data* data = nullptr;
        cgltf_result res = cgltf_parse_file(&options, filePath.c_str(), &data);
        if (res != cgltf_result_success || !data) {
            std::cerr << "[VERO glTF] Failed to parse: " << filePath << " (err=" << int(res) << ")\n";
            return false;
        }
        res = cgltf_load_buffers(&options, data, filePath.c_str());
        if (res != cgltf_result_success) {
            std::cerr << "[VERO glTF] Failed to load buffers for: " << filePath << "\n";
    
        // Parse skins (inverseBindMatrices + joint hierarchy)
        if (data->skins_count > 0) {
            const cgltf_skin& sk = data->skins[0];
            out.skin.name = sk.name ? sk.name : "Armature";
            out.skin.joints.resize(sk.joints_count);
            for (cgltf_size j = 0; j < sk.joints_count; ++j) {
                const cgltf_node* jn = sk.joints[j];
                auto& dst = out.skin.joints[j];
                dst.name = (jn && jn->name) ? jn->name : ("joint_" + std::to_string(j));
                if (jn && jn->has_translation) dst.bindTranslation = {jn->translation[0], jn->translation[1], jn->translation[2]};
                if (jn && jn->has_rotation)    dst.bindRotation = {jn->rotation[0], jn->rotation[1], jn->rotation[2], jn->rotation[3]};
                if (jn && jn->has_scale)       dst.bindScale = {jn->scale[0], jn->scale[1], jn->scale[2]};
                if (sk.inverse_bind_matrices) {
                    cgltf_accessor_read_float(sk.inverse_bind_matrices, j, dst.inverseBindMatrix, 16);
                }
                if (jn && jn->parent) {
                    for (cgltf_size p = 0; p < sk.joints_count; ++p) {
                        if (sk.joints[p] == jn->parent) { dst.parentIndex = int(p); break; }
                    }
                }
            }
        }
        // Parse animation clips
        for (cgltf_size a = 0; a < data->animations_count; ++a) {
            const cgltf_animation& anim = data->animations[a];
            AnimationClip clip{};
            clip.name = anim.name ? anim.name : ("Clip_" + std::to_string(a));
            for (cgltf_size c = 0; c < anim.channels_count; ++c) {
                const cgltf_animation_channel& ch = anim.channels[c];
                if (!ch.sampler || !ch.sampler->input || !ch.sampler->output || !ch.target_node) continue;
                int jIdx = -1;
                if (data->skins_count > 0) {
                    for (cgltf_size j = 0; j < data->skins[0].joints_count; ++j) {
                        if (data->skins[0].joints[j] == ch.target_node) { jIdx = int(j); break; }
                    }
                }
                AnimSamplerTrack tr{};
                tr.jointIndex = jIdx;
                if (ch.target_path == cgltf_animation_path_type_translation) tr.path = "translation";
                else if (ch.target_path == cgltf_animation_path_type_rotation) tr.path = "rotation";
                else if (ch.target_path == cgltf_animation_path_type_scale) tr.path = "scale";
                else continue;
                cgltf_size kc = ch.sampler->input->count;
                tr.times.resize(kc);
                tr.values.resize(kc);
                for (cgltf_size k = 0; k < kc; ++k) {
                    cgltf_float t = 0.0f;
                    cgltf_accessor_read_float(ch.sampler->input, k, &t, 1);
                    tr.times[k] = float(t);
                    clip.duration = std::max(clip.duration, float(t));
                    cgltf_float v[4] = {0,0,0,1};
                    cgltf_size comps = (tr.path == "rotation") ? 4 : 3;
                    cgltf_accessor_read_float(ch.sampler->output, k, v, comps);
                    tr.values[k] = {float(v[0]), float(v[1]), float(v[2]), float(v[3])};
                }
                clip.tracks.push_back(std::move(tr));
            }
            out.animations.push_back(std::move(clip));
        }

        cgltf_free(data);
            return false;
        }

        auto extractTexUri = [&](const cgltf_texture_view& tv) -> std::string {
            if (tv.texture && tv.texture->image && tv.texture->image->uri) {
                return std::string(tv.texture->image->uri);
            }
            return {};
        };

        auto appendPrimitive = [&](const cgltf_primitive& prim, const float mat[16]) {
            if (prim.type != cgltf_primitive_type_triangles) return;

            const cgltf_accessor* posAcc = nullptr;
            const cgltf_accessor* nrmAcc = nullptr;
            const cgltf_accessor* tanAcc = nullptr;
            const cgltf_accessor* uvAcc  = nullptr;
            const cgltf_accessor* jntAcc = nullptr;
            const cgltf_accessor* wgtAcc = nullptr;

            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                const auto& attr = prim.attributes[a];
                if (attr.type == cgltf_attribute_type_position) posAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_normal) nrmAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_tangent) tanAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) uvAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_joints && attr.index == 0) jntAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_weights && attr.index == 0) wgtAcc = attr.data;
            }
            if (!posAcc || posAcc->count == 0) return;

            if (prim.material) {
                if (prim.material->alpha_mode == cgltf_alpha_mode_mask) {
                    out.alphaCutoff = prim.material->alpha_cutoff > 0.0f ? prim.material->alpha_cutoff : 0.5f;
                }
                if (prim.material->has_pbr_metallic_roughness) {
                    if (out.albedoTexUri.empty())
                        out.albedoTexUri = extractTexUri(prim.material->pbr_metallic_roughness.base_color_texture);
                    if (out.roughTexUri.empty())
                        out.roughTexUri = extractTexUri(prim.material->pbr_metallic_roughness.metallic_roughness_texture);
                }
                if (out.normalTexUri.empty())
                    out.normalTexUri = extractTexUri(prim.material->normal_texture);
            }

            uint32_t baseVert = uint32_t(out.positions.size() / 3);
            std::vector<Vec3> localPos(posAcc->count);
            std::vector<Vec3> localNrm(posAcc->count, Vec3(0, 1, 0));
            std::vector<Vec4> localTan(posAcc->count, Vec4(1, 0, 0, 1));
            std::vector<float> localU(posAcc->count, 0.0f);
            std::vector<float> localV(posAcc->count, 0.0f);

            for (cgltf_size i = 0; i < posAcc->count; ++i) {
                float p[3] = {0, 0, 0};
                cgltf_accessor_read_float(posAcc, i, p, 3);
                // Transform position by node world matrix (column-major)
                float wx = mat[0]*p[0] + mat[4]*p[1] + mat[8]*p[2]  + mat[12];
                float wy = mat[1]*p[0] + mat[5]*p[1] + mat[9]*p[2]  + mat[13];
                float wz = mat[2]*p[0] + mat[6]*p[1] + mat[10]*p[2] + mat[14];
                localPos[i] = Vec3(wx, wy, wz);
                out.positions.push_back(wx);
                out.positions.push_back(wy);
                out.positions.push_back(wz);

                if (nrmAcc && i < nrmAcc->count) {
                    float n[3] = {0, 1, 0};
                    cgltf_accessor_read_float(nrmAcc, i, n, 3);
                    float nx = mat[0]*n[0] + mat[4]*n[1] + mat[8]*n[2];
                    float ny = mat[1]*n[0] + mat[5]*n[1] + mat[9]*n[2];
                    float nz = mat[2]*n[0] + mat[6]*n[1] + mat[10]*n[2];
                    localNrm[i] = normalize(Vec3(nx, ny, nz));
                }
                if (tanAcc && i < tanAcc->count) {
                    float t[4] = {1, 0, 0, 1};
                    cgltf_accessor_read_float(tanAcc, i, t, 4);
                    float tx = mat[0]*t[0] + mat[4]*t[1] + mat[8]*t[2];
                    float ty = mat[1]*t[0] + mat[5]*t[1] + mat[9]*t[2];
                    float tz = mat[2]*t[0] + mat[6]*t[1] + mat[10]*t[2];
                    Vec3 tn = normalize(Vec3(tx, ty, tz));
                    localTan[i] = Vec4(tn, t[3]);
                }
                if (uvAcc && i < uvAcc->count) {
                    float uv[2] = {0, 0};
                    cgltf_accessor_read_float(uvAcc, i, uv, 2);
                    localU[i] = uv[0];
                    localV[i] = uv[1];
                }
            }

            cgltf_size idxCount = prim.indices ? prim.indices->count : posAcc->count;
            cgltf_size triCnt = idxCount / 3;
            for (cgltf_size t = 0; t < triCnt; ++t) {
                uint32_t i0 = prim.indices ? uint32_t(cgltf_accessor_read_index(prim.indices, t * 3 + 0)) : uint32_t(t * 3 + 0);
                uint32_t i1 = prim.indices ? uint32_t(cgltf_accessor_read_index(prim.indices, t * 3 + 1)) : uint32_t(t * 3 + 1);
                uint32_t i2 = prim.indices ? uint32_t(cgltf_accessor_read_index(prim.indices, t * 3 + 2)) : uint32_t(t * 3 + 2);
                if (i0 >= posAcc->count || i1 >= posAcc->count || i2 >= posAcc->count) continue;

                out.indices.push_back(baseVert + i0);
                out.indices.push_back(baseVert + i1);
                out.indices.push_back(baseVert + i2);

                // Compute geometric fallback normal/tangent if missing
                Vec3 e1 = localPos[i1] - localPos[i0];
                Vec3 e2 = localPos[i2] - localPos[i0];
                Vec3 geoN = normalize(cross(e1, e2));

                uint32_t vIdx[3] = {i0, i1, i2};
                for (int k = 0; k < 3; ++k) {
                    uint32_t vi = vIdx[k];
                    Vec3 n = nrmAcc ? localNrm[vi] : geoN;
                    Vec3 tang = tanAcc ? Vec3(localTan[vi].x, localTan[vi].y, localTan[vi].z)
                                       : normalize(std::abs(n.y) < 0.99f ? cross(Vec3(0, 1, 0), n) : cross(Vec3(1, 0, 0), n));
                    out.triNormals.push_back(Vec4(n, 0.0f));
                    RtMeshVertexAttr va{};
                    va.normal_u  = Vec4(n, localU[vi]);
                    va.tangent_v = Vec4(tang, localV[vi]);
                    out.triAttrs.push_back(va);
                }
            }
        };

        // Traverse nodes (respecting node transforms) or fallback to raw meshes
        if (data->nodes_count > 0) {
            for (cgltf_size n = 0; n < data->nodes_count; ++n) {
                const cgltf_node& node = data->nodes[n];
                if (!node.mesh) continue;
                cgltf_float worldMat[16];
                cgltf_node_transform_world(&node, worldMat);
                for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
                    appendPrimitive(node.mesh->primitives[p], worldMat);
                }
            }
        } else {
            const float ident[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
            for (cgltf_size m = 0; m < data->meshes_count; ++m) {
                for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p) {
                    appendPrimitive(data->meshes[m].primitives[p], ident);
                }
            }
        }

        cgltf_free(data);
        if (out.indices.empty()) {
            std::cerr << "[VERO glTF] No triangles found in: " << filePath << "\n";
            return false;
        }
        std::cout << "[VERO glTF] Loaded " << filePath << " (" << out.vertCount()
                  << " verts, " << out.triCount() << " tris"
                  << (out.alphaCutoff > 0.0f ? ", alpha-cutout" : "") << ")\n";
        return true;
    }
};

} // namespace aether
