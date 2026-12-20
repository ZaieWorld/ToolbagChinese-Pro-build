#pragma once

// Select a unique best text-draw candidate from already scored methods.
template<class Address>
class TextTargetSelection {
public:
    void consider(Address method, int compileTargets, int measureTargets) {
        if (!method || !compileTargets || measureTargets != 1) return;
        const int value = compileTargets * 10 + measureTargets;
        if (value > bestScore) {
            bestMethod = method;
            bestScore = value;
            ambiguous = false;
        } else if (value == bestScore && method != bestMethod) {
            ambiguous = true;
        }
    }

    Address selected() const { return ambiguous ? Address{} : bestMethod; }

private:
    Address bestMethod{};
    int bestScore = 0;
    bool ambiguous = false;
};
