#pragma once
// VERO Engine v0.6.0 — Editor Undo/Redo Stack (Scene Snapshot History)

#include <deque>
#include <string>

namespace vero {

struct UndoEntry {
    std::string label;
    std::string snapshotJson;
};

class UndoRedoStack {
public:
    explicit UndoRedoStack(size_t maxDepth = 64) : maxDepth_(maxDepth > 4 ? maxDepth : 4) {}

    // Push state BEFORE mutating scene (or record baseline)
    void pushUndo(const std::string& label, const std::string& sceneJson) {
        if (sceneJson.empty()) return;
        if (!undoStack_.empty() && undoStack_.back().snapshotJson == sceneJson) return;
        undoStack_.push_back({label, sceneJson});
        if (undoStack_.size() > maxDepth_) undoStack_.pop_front();
        redoStack_.clear();
    }

    bool canUndo() const { return !undoStack_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }
    size_t undoCount() const { return undoStack_.size(); }
    size_t redoCount() const { return redoStack_.size(); }

    // Pop latest undo state and push current state onto redo stack
    bool undo(const std::string& currentSceneJson, std::string& outRestoreJson, std::string* outLabel = nullptr) {
        if (undoStack_.empty()) return false;
        UndoEntry e = std::move(undoStack_.back());
        undoStack_.pop_back();
        redoStack_.push_back({e.label, currentSceneJson});
        if (redoStack_.size() > maxDepth_) redoStack_.pop_front();
        outRestoreJson = std::move(e.snapshotJson);
        if (outLabel) *outLabel = e.label;
        return true;
    }

    // Pop latest redo state and push current state back onto undo stack
    bool redo(const std::string& currentSceneJson, std::string& outRestoreJson, std::string* outLabel = nullptr) {
        if (redoStack_.empty()) return false;
        UndoEntry e = std::move(redoStack_.back());
        redoStack_.pop_back();
        undoStack_.push_back({e.label, currentSceneJson});
        if (undoStack_.size() > maxDepth_) undoStack_.pop_front();
        outRestoreJson = std::move(e.snapshotJson);
        if (outLabel) *outLabel = e.label;
        return true;
    }

    void clear() {
        undoStack_.clear();
        redoStack_.clear();
    }

private:
    size_t maxDepth_ = 64;
    std::deque<UndoEntry> undoStack_;
    std::deque<UndoEntry> redoStack_;
};

} // namespace vero
