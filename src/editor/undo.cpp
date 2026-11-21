#include "editor/undo.h"

namespace eng {

UndoStack::UndoStack(std::size_t limit) : limit_(limit > 0 ? limit : 1) {}

void UndoStack::empurrar_undo(const std::string& estado, EntityId sel) {
    undo_.push_back(estado);
    undo_sel_.push_back(sel);
    // Limite: o passo mais antigo cai (a pilha não cresce sem teto).
    while (undo_.size() > limit_) {
        undo_.erase(undo_.begin());
        undo_sel_.erase(undo_sel_.begin());
    }
}

void UndoStack::reset(const std::string& estado, EntityId sel) {
    clear();
    atual_ = estado;
    atual_selecao_ = sel;
    tem_atual_ = true;
}

void UndoStack::clear() {
    undo_.clear();
    undo_sel_.clear();
    redo_.clear();
    redo_sel_.clear();
    atual_.clear();
    atual_selecao_ = kNoEntity;
    tem_atual_ = false;
}

bool UndoStack::commit(const std::string& estado, EntityId sel) {
    if (tem_atual_ && estado == atual_) {
        atual_selecao_ = sel;  // mesma cena: só anda a seleção, não empilha
        return false;
    }
    if (tem_atual_) empurrar_undo(atual_, atual_selecao_);
    atual_ = estado;
    atual_selecao_ = sel;
    tem_atual_ = true;
    redo_.clear();  // editar depois de desfazer joga o redo fora
    redo_sel_.clear();
    return true;
}

bool UndoStack::undo(std::string& estado, EntityId& sel) {
    if (undo_.empty()) return false;
    redo_.push_back(atual_);
    redo_sel_.push_back(atual_selecao_);
    atual_ = undo_.back();
    atual_selecao_ = undo_sel_.back();
    undo_.pop_back();
    undo_sel_.pop_back();
    estado = atual_;
    sel = atual_selecao_;
    return true;
}

bool UndoStack::redo(std::string& estado, EntityId& sel) {
    if (redo_.empty()) return false;
    empurrar_undo(atual_, atual_selecao_);
    atual_ = redo_.back();
    atual_selecao_ = redo_sel_.back();
    redo_.pop_back();
    redo_sel_.pop_back();
    estado = atual_;
    sel = atual_selecao_;
    return true;
}

}  // namespace eng
