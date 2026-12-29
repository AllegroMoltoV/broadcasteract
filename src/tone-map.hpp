// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <string>
#include <map>
namespace act {
struct SampleDef {
	std::string name;
	Instrument value;
};
using ToneMap = std::map<std::string, SampleDef>;
}
