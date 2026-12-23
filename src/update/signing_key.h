// The public half of the release signing key (BCRYPT_ECCPUBLIC_BLOB, ECDSA P-256).
// tools/make_signing_key.ps1 writes this file. The private half is never in the
// repository. While this is empty, the app does not look for updates.
#pragma once

#include <string_view>

namespace mdpp::update {

inline constexpr std::string_view kSigningKey{};

} // namespace mdpp::update
