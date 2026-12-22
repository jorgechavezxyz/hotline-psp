#pragma once
// First instance matching an id, object, self, other or all. A missing one gives a blank stand-in and a warning.
Instance* find_inst(float target, Instance* self, Instance* other);
inline Instance* inst(float target, Instance* self, Instance* other) { return find_inst(target, self, other); }
