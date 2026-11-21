#pragma once
// Undo/redo por instantâneo da cena em JSON (ADR-003 já dá o formato canônico).
//
// Por que instantâneo e não comando invertível: o critério é "desfazer devolve o estado
// anterior byte-idêntico no JSON", e o instantâneo dá isso de graça, sem escrever (e
// manter) o inverso de cada operação. O custo é memória: ~2 KB por passo, com limite.
#include <cstddef>
#include <string>
#include <vector>

#include "scene/scene.h"

namespace eng {

class UndoStack {
public:
    explicit UndoStack(std::size_t limit = 64);

    // Estado inicial (o "salvo"), que não pode ser desfeito para antes dele.
    void reset(const std::string& estado, EntityId selecao = kNoEntity);

    // Grava o estado atual como novo topo. Devolve false (e não empilha) se for igual
    // ao topo: é o que evita uma entrada por frame enquanto o mouse arrasta.
    bool commit(const std::string& estado, EntityId selecao = kNoEntity);

    bool undo(std::string& estado, EntityId& selecao);
    bool redo(std::string& estado, EntityId& selecao);

    std::size_t undo_count() const { return undo_.size(); }
    std::size_t redo_count() const { return redo_.size(); }
    std::size_t limit() const { return limit_; }
    bool tem_atual() const { return tem_atual_; }
    const std::string& atual() const { return atual_; }
    EntityId atual_selecao() const { return atual_selecao_; }

    void clear();

private:
    void empurrar_undo(const std::string& estado, EntityId sel);
    std::size_t limit_;
    std::vector<std::string> undo_;
    std::vector<EntityId> undo_sel_;
    std::vector<std::string> redo_;
    std::vector<EntityId> redo_sel_;
    std::string atual_;
    EntityId atual_selecao_ = kNoEntity;
    bool tem_atual_ = false;
};

}  // namespace eng
