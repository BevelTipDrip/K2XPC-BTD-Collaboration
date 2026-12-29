// What online play has only on Windows: a server on this PC (runtime/src/local_server.h) and two copies of K2XPC side by side (two_copies.cpp).
#include "../../runtime/src/local_server.h"
bool local_server_installed(const std::filesystem::path&) { return false; }
void local_server_start(const std::filesystem::path&) {}
void local_server_stop() {}
bool local_server_elsewhere(const std::filesystem::path&) { return false; }
bool local_server_older(const std::filesystem::path&, const std::filesystem::path&) { return false; }
ServerState local_server_state(std::string* why) { if (why) why->clear(); return ServerState::missing; }
std::filesystem::path local_server_certificate(const std::filesystem::path&) { return {}; }
bool pad_mine() { return true; }
