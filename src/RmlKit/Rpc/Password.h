#pragma once

#include <string>
#include <string_view>

namespace RmlKit::Rpc {

//! Hashes a password with Argon2id and a random salt, in the PHC format: "$argon2id$v=19$m=19456,t=2,p=1$salt$hash". The hash takes about 50 ms, so call it in a worker handler.
std::string hashPassword(std::string_view password);

//! True when the password gives the hash; the time of the comparison does not depend on the hash.
bool checkPassword(std::string_view password, std::string_view hash);

//! A new random session token: 64 hex digits.
std::string newToken();

//! The key of a token in the TokenStore: a BLAKE2b hash, so a copy of the store gives no usable tokens.
std::string tokenKey(std::string_view token);

}
