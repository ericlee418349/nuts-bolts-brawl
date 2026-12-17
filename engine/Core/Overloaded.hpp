#pragma once

namespace nuts_bolts {

// One function object out of several lambdas, for std::visit over a variant: leave out an
// alternative and the call does not compile.
template <class... Fns>
struct Overloaded : Fns... {
    using Fns::operator()...;
};
// Clang before 17 cannot deduce an aggregate's template arguments without this.
template <class... Fns>
Overloaded(Fns...) -> Overloaded<Fns...>;

} // namespace nuts_bolts
