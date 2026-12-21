#pragma once

#include "menuSZK/IEventListener.h"

template<typename... Args>
class EventListener : public IEventListener<Args...> {
public:
    using Callback = typename IEventListener<Args...>::Callback;

    void Add(const Callback& cb) override {
        callbacks.push_back(cb);
    }

    void Emit(Args... args) override {
        // Um ouvinte pode chamar Add() durante o Emit (ex.: nasce uma IA nova): o vector realoca e o
        // "for" por referencia lia memoria invalida. Percorre por indice, so ate o tamanho de agora, com copia.
        const size_t count = callbacks.size();
        for (size_t i = 0; i < count && i < callbacks.size(); ++i) {
            Callback cb = callbacks[i];
            cb(args...);
        }
    }

private:
    std::vector<Callback> callbacks;
};