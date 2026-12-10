// Pingus - A free Lemmings clone
// Copyright (C) 2026 Pingus Wii U port contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef HEADER_PINGUS_WIIU_WIIU_GCADAPTER_HPP
#define HEADER_PINGUS_WIIU_WIIU_GCADAPTER_HPP

#include "wiiu/wiiu_input.hpp"

namespace pingus::wiiu::gcadapter {

/** Official GameCube controller adapter (WUP-028, the Smash Bros. one),
    read over USB HID (nsyshid): up to 2 adapters with 4 controllers each.

    Mapping onto the logical buttons of wiiu_input.hpp (and so onto
    data/controller/wiiu.scm):
      main stick -> left stick (cursor)    C stick -> right stick (camera)
      A -> A, B -> B, X -> X, Y -> Y       Start -> PLUS (pause)
      Z -> MINUS (give up)                 R -> ZR (click)
      L -> R (next ability)                D-pad -> D-pad (camera) */
void init();
void shutdown();

/** Add the state of all connected GameCube controllers. */
void merge(input::State& state);

} // namespace pingus::wiiu::gcadapter

#endif

/* EOF */
