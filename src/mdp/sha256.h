// SPDX-License-Identifier: MIT
// Portable SHA-256, so the MDP core has no platform dependency.
#pragma once

#include <string>
#include <string_view>

namespace mdpp::mdp {

std::string Sha256Hex(std::string_view data);

} // namespace mdpp::mdp
