#pragma once
#include <cstddef>
#include <string>

// 生成密码学随机十六进制串，用于启动编号和本地会话 token。
std::string randomHex(std::size_t bytes = 16);
