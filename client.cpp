#include <iostream>
#include <string>
#include <thread>
#include <cstring>
#include <vector>
#include <fstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

#include "crypto.h"

SOCKET sock;
bool running = true;
std::string username;
std::vector<std::string> ignore_list;
std::string ENCRYPTION_KEY = "MySecretKey2024!@#$%^&*()";

// ============================================
// 加密发送/接收
// ============================================

void safe_send(const std::string& msg) {
    std::string encrypted = Crypto::encrypt(msg, ENCRYPTION_KEY);
    send(sock, encrypted.c_str(), encrypted.length(), 0);
}

std::string safe_recv() {
    char buffer[4096];
    int len = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (len <= 0) return "";
    buffer[len] = '\0';
    std::string encrypted(buffer);
    return Crypto::decrypt(encrypted, ENCRYPTION_KEY);
}

// ============================================
// 配置（修复端口读取）
// ============================================

std::pair<std::string, int> load_config() {
    std::ifstream file("client_config.txt");
    if (!file.is_open()) {
        std::ofstream out("client_config.txt");
        out << "server_ip=127.0.0.1\n";
        out << "port=8888\n";
        out.close();
        return {"127.0.0.1", 8888};
    }
    std::string line, ip = "127.0.0.1";
    int port = 8888;
    while (std::getline(file, line)) {
        if (line.rfind("server_ip=", 0) == 0) {
            ip = line.substr(10);
        }
        if (line.rfind("port=", 0) == 0) {
            try {
                port = std::stoi(line.substr(5));
            } catch (...) {
                port = 8888;
            }
        }
    }
    file.close();
    return {ip, port};
}

void save_config(const std::string& ip, int port) {
    std::ofstream file("client_config.txt");
    file << "server_ip=" << ip << "\n";
    file << "port=" << port << "\n";
    file.close();
}

// ============================================
// 屏蔽
// ============================================

bool is_ignored(const std::string& msg) {
    for (const auto& name : ignore_list) {
        std::string prefix = "[" + name + "]: ";
        if (msg.find(prefix) == 0) return true;
        std::string private_prefix = "[私聊] " + name + ": ";
        if (msg.find(private_prefix) == 0) return true;
    }
    return false;
}

void receive_messages() {
    while (running) {
        std::string msg = safe_recv();
        if (msg.empty()) {
            std::cout << "\n❌ 服务器已断开连接\n";
            running = false;
            break;
        }
        if (is_ignored(msg)) continue;
        std::cout << msg << std::endl;
    }
}

// ============================================
// 连接服务器
// ============================================

bool connect_to_server(std::string& ip, int& port) {
    sock = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

    if (connect(sock, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        closesocket(sock);
        sock = INVALID_SOCKET;
        return false;
    }
    return true;
}

// ============================================
// 主函数
// ============================================

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    WSADATA wsa;
    WSAStartup(MAKEWORD(2,2), &wsa);
#endif

    std::cout << "========================================\n";
    std::cout << "  聊天室客户端 v3.0\n";
    std::cout << "========================================\n";
    std::cout << "  加密: XOR + Base64\n";
    std::cout << "========================================\n";

    // ============================================
    // 读取配置
    // ============================================

    auto config = load_config();
    std::string default_ip = config.first;
    int default_port = config.second;
    std::string ip = default_ip;
    int port = default_port;
    bool connected = false;

    // 先尝试用默认配置连接
    std::cout << "🔄 正在连接 " << ip << ":" << port << " ...\n";
    
    if (connect_to_server(ip, port)) {
        std::cout << "✅ 已连接到服务器\n";
        connected = true;
    } else {
        std::cout << "❌ 连接失败，请手动输入服务器地址\n";
        std::cout << "========================================\n";
        
        while (!connected) {
            std::cout << "服务器IP (默认 " << ip << "): ";
            std::string input_ip;
            std::getline(std::cin, input_ip);
            
            if (input_ip == "q" || input_ip == "Q" || input_ip == "quit" || input_ip == "exit") {
                std::cout << "👋 已退出\n";
                closesocket(sock);
                WSACleanup();
                return 0;
            }
            
            if (!input_ip.empty()) ip = input_ip;
            
            std::cout << "服务器端口 (默认 " << port << "): ";
            std::string input_port;
            std::getline(std::cin, input_port);
            
            if (input_port == "q" || input_port == "Q" || input_port == "quit" || input_port == "exit") {
                std::cout << "👋 已退出\n";
                closesocket(sock);
                WSACleanup();
                return 0;
            }
            
            if (!input_port.empty()) {
                try {
                    port = std::stoi(input_port);
                } catch (...) {
                    std::cout << "❌ 端口格式错误，使用默认端口\n";
                }
            }
            
            std::cout << "🔄 正在连接 " << ip << ":" << port << " ...\n";
            if (connect_to_server(ip, port)) {
                std::cout << "✅ 已连接到服务器\n";
                connected = true;
                save_config(ip, port);
            } else {
                std::cout << "❌ 连接失败，请重新输入 (输入 q 退出)\n";
                std::cout << "----------------------------------------\n";
            }
        }
    }

    // ============================================
    // 登录
    // ============================================

    std::cout << "请输入用户名: ";
    std::getline(std::cin, username);
    if (username.empty()) { std::cout << "❌ 用户名不能为空\n"; return 1; }

    std::string password;
    bool login_success = false;

    while (!login_success) {
        std::cout << "请输入密码 (首次登录自动注册): ";
        std::getline(std::cin, password);
        if (password.empty()) {
            std::cout << "❌ 密码不能为空\n";
            continue;
        }

        std::string login_data = username + ":" + password;
        safe_send(login_data);

        std::string resp = safe_recv();
        if (resp.empty()) {
            std::cout << "❌ 服务器无响应\n";
            return 1;
        }

        if (resp == "登录成功" || resp == "注册成功" || resp == "密码设置成功") {
            std::cout << "✅ " << resp << "！\n";
            login_success = true;
        } else if (resp == "密码错误") {
            std::cout << "❌ 密码错误，请重新输入\n";
        } else if (resp == "需要设置密码") {
            std::cout << "❌ 该账号需要设置密码，请重新输入\n";
        } else {
            std::cout << "❌ " << resp << "\n";
            return 1;
        }
    }

    std::cout << "命令: /help 查看所有命令\n";
    std::cout << "========================================\n";

    std::thread recv_thread(receive_messages);
    recv_thread.detach();

    while (running) {
        std::string msg;
        std::getline(std::cin, msg);
        
        if (msg == "/quit") {
            running = false;
            break;
        }
        
        if (msg == "/clear") {
            system("cls");
            continue;
        }
        
        if (msg.rfind("/ignore ", 0) == 0) {
            std::string target = msg.substr(8);
            if (target.empty()) {
                std::cout << "用法: /ignore 用户名\n";
                continue;
            }
            bool already = false;
            for (const auto& name : ignore_list) {
                if (name == target) { already = true; break; }
            }
            if (already) {
                std::cout << "已屏蔽 " << target << "\n";
                continue;
            }
            ignore_list.push_back(target);
            std::cout << "已屏蔽 " << target << " 的消息\n";
            continue;
        }
        
        if (msg.rfind("/listen ", 0) == 0) {
            std::string target = msg.substr(8);
            if (target.empty()) {
                std::cout << "用法: /listen 用户名\n";
                continue;
            }
            for (auto it = ignore_list.begin(); it != ignore_list.end(); ++it) {
                if (*it == target) {
                    ignore_list.erase(it);
                    std::cout << "已取消屏蔽 " << target << "\n";
                    break;
                }
            }
            continue;
        }
        
        if (!msg.empty()) {
            safe_send(msg);
        }
    }

    closesocket(sock);
#ifdef _WIN32
    WSACleanup();
#endif
    std::cout << "已退出聊天室\n";
    return 0;
}