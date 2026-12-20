#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include "../text_target_selection.h"

int main() {
    int first = 0, second = 0, third = 0;
    // Missing candidates and invalid call counts cannot be selected.
    {
        TextTargetSelection<int*> selection;
        assert(selection.selected() == nullptr);
        selection.consider(nullptr, 1, 1);
        selection.consider(&first, 0, 1);
        selection.consider(&second, 1, 0);
        selection.consider(&third, 1, 2);
        assert(selection.selected() == nullptr);
    }
    // A unique highest score wins, including repeated sightings of one method.
    {
        TextTargetSelection<int*> selection;
        selection.consider(&first, 1, 1);
        selection.consider(&second, 2, 1);
        selection.consider(&second, 2, 1);
        assert(selection.selected() == &second);
    }
    // Equal scores for different methods are ambiguous until a stronger match.
    {
        TextTargetSelection<int*> selection;
        selection.consider(&first, 1, 1);
        selection.consider(&second, 1, 1);
        assert(selection.selected() == nullptr);
        selection.consider(&third, 2, 1);
        assert(selection.selected() == &third);
        selection.consider(&second, 2, 1);
        assert(selection.selected() == nullptr);
    }
    std::puts("Text target selection passed");
}
