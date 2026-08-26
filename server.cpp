#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <thread>
#include <mutex>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <conio.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

#include "crypto.h"

// ============================================
// 全局变量
// ============================================

std::map<std::string, SOCKET> clients;
std::map<std::string, std::string> users;
std::mutex clients_mutex;
bool server_running = true;

std::vector<std::string> admin_list;
std::string admin_password = "123456";
std::string ENCRYPTION_KEY = "MySecretKey2024!@#$%^&*()";

// ============================================
// 从控制台读取一行宽字符并转为 UTF-8
// ============================================

std::string read_console_utf8() {
#ifdef _WIN32
    wchar_t buffer[4096];
    DWORD chars_read = 0;
    HANDLE hCon = GetStdHandle(STD_INPUT_HANDLE);
    
    if (ReadConsoleW(hCon, buffer, 4096, &chars_read, NULL) && chars_read > 0) {
        // 去除末尾的 \r\n 或 \n
        if (chars_read >= 2 && buffer[chars_read - 2] == L'\r' && buffer[chars_read - 1] == L'\n') {
            buffer[chars_read - 2] = L'\0';
            chars_read -= 2;
        } else if (chars_read >= 1 && buffer[chars_read - 1] == L'\n') {
            buffer[chars_read - 1] = L'\0';
            chars_read -= 1;
        } else if (chars_read >= 1 && buffer[chars_read - 1] == L'\r') {
            buffer[chars_read - 1] = L'\0';
            chars_read -= 1;
        }
        
        // 宽字符转 UTF-8
        int utf8_len = WideCharToMultiByte(CP_UTF8, 0, buffer, -1, NULL, 0, NULL, NULL);
        if (utf8_len > 0) {
            std::vector<char> utf8_buf(utf8_len);
            WideCharToMultiByte(CP_UTF8, 0, buffer, -1, utf8_buf.data(), utf8_len, NULL, NULL);
            return std::string(utf8_buf.data(), utf8_len - 1);  // 去掉结尾 '\0'
        }
    }
#endif
    // 回退方案
    std::string line;
    std::getline(std::cin, line);
    return line;
}

// ============================================
// 加密发送/接收
// ============================================

void safe_send(SOCKET sock, const std::string& msg) {
    if (sock != INVALID_SOCKET) {
        std::string encrypted = Crypto::encrypt(msg, ENCRYPTION_KEY);
        send(sock, encrypted.c_str(), encrypted.length(), 0);
    }
}

std::string safe_recv(SOCKET sock) {
    char buffer[4096];
    int len = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (len <= 0) return "";
    buffer[len] = '\0';
    std::string encrypted(buffer);
    return Crypto::decrypt(encrypted, ENCRYPTION_KEY);
}

// ============================================
// 用户管理
// ============================================

void load_users() {
    std::ifstream file("users.txt");
    if (!file.is_open()) {
        std::ofstream out("users.txt");
        out << "admin:123456\n";
        out.close();
        std::cout << "已创建默认用户文件 users.txt\n";
        return;
    }
    std::string line;
    users.clear();
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        size_t pos = line.find(':');
        if (pos != std::string::npos) {
            std::string username = line.substr(0, pos);
            std::string password = line.substr(pos + 1);
            users[username] = password;
        }
    }
    file.close();
    std::cout << "已加载 " << users.size() << " 个用户\n";
}

void save_users() {
    std::ofstream file("users.txt");
    for (const auto& pair : users) {
        file << pair.first << ":" << pair.second << "\n";
    }
    file.close();
}

// ============================================
// 配置文件
// ============================================

void save_op_list() {
    std::ofstream file("op.txt");
    for (const auto& name : admin_list) {
        file << name << "\n";
    }
    file.close();
}

void load_op_list() {
    std::ifstream file("op.txt");
    if (!file.is_open()) {
        admin_list.push_back("admin");
        admin_list.push_back("管理员");
        save_op_list();
        return;
    }
    std::string line;
    admin_list.clear();
    while (std::getline(file, line)) {
        if (!line.empty()) {
            admin_list.push_back(line);
        }
    }
    file.close();
    std::cout << "已加载 " << admin_list.size() << " 个管理员\n";
}

void load_config() {
    std::ifstream file("config.txt");
    if (!file.is_open()) {
        std::ofstream out("config.txt");
        out << "password=awmwah\n";
        out << "port=8888\n";
        out.close();
        return;
    }
    std::string line;
    while (std::getline(file, line)) {
        if (line.rfind("password=", 0) == 0) {
            admin_password = line.substr(9);
        }
    }
    file.close();
}

bool is_admin(const std::string& username) {
    for (const auto& name : admin_list) {
        if (name == username) return true;
    }
    return false;
}

// ============================================
// 广播
// ============================================

void broadcast(const std::string& msg, const std::string& exclude = "") {
    std::lock_guard<std::mutex> lock(clients_mutex);
    for (auto& pair : clients) {
        if (pair.first != exclude) {
            safe_send(pair.second, msg);
        }
    }
}

// ============================================
// 处理客户端
// ============================================

void handle_client(SOCKET client_sock) {
    char buffer[4096];
    std::string username;

    // 登录验证
    std::string login_data = safe_recv(client_sock);
    if (login_data.empty()) {
        closesocket(client_sock);
        return;
    }
    
    size_t pos = login_data.find(':');
    if (pos == std::string::npos) {
        safe_send(client_sock, "登录格式错误");
        closesocket(client_sock);
        return;
    }
    
    username = login_data.substr(0, pos);
    std::string password = login_data.substr(pos + 1);
    
    // ============================================
    // 🔥 禁止默认管理员在客户端登录
    // ============================================
    
    if (username == "admin" || username == "管理员") {
        safe_send(client_sock, "该账号只能在服务器控制台使用");
        closesocket(client_sock);
        std::cout << "❌ 拒绝客户端登录: " << username << " (默认管理员)\n";
        return;
    }
    
    // ============================================
    // 其他用户正常登录
    // ============================================
    
    auto it = users.find(username);
    if (it == users.end()) {
        if (password.empty()) {
            safe_send(client_sock, "需要设置密码");
            closesocket(client_sock);
            return;
        }
        users[username] = password;
        save_users();
        std::cout << "📝 新用户注册: " << username << "\n";
        safe_send(client_sock, "注册成功");
        
    } else {
        if (it->second.empty()) {
            if (password.empty()) {
                safe_send(client_sock, "需要设置密码");
                closesocket(client_sock);
                return;
            }
            it->second = password;
            save_users();
            std::cout << "🔑 " << username << " 设置了密码\n";
            safe_send(client_sock, "密码设置成功");
            
        } else {
            if (password != it->second) {
                safe_send(client_sock, "密码错误");
                closesocket(client_sock);
                std::cout << "❌ 登录失败: " << username << " (密码错误)\n";
                return;
            }
            safe_send(client_sock, "登录成功");
        }
    }
    
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        if (clients.find(username) != clients.end()) {
            safe_send(client_sock, "用户已在别处登录");
            closesocket(client_sock);
            return;
        }
        clients[username] = client_sock;
    }

    std::cout << "✅ " << username << " 加入了聊天室\n";
    broadcast(username + " 加入了聊天室");

    while (true) {
        std::string msg = safe_recv(client_sock);
        if (msg.empty()) break;

        if (msg[0] == '/') {
            if (msg == "/quit") {
                break;
            }

            if (msg == "/list") {
                std::lock_guard<std::mutex> lock(clients_mutex);
                std::string list = "在线用户: ";
                for (auto& pair : clients) {
                    list += pair.first + " ";
                }
                safe_send(client_sock, list);
                continue;
            }

            if (msg == "/help") {
                std::string help =
                    "\n========================================\n"
                    "  聊天室命令帮助\n"
                    "========================================\n"
                    "  /help       显示此帮助信息\n"
                    "  /list       查看在线用户列表\n"
                    "  /tell <用户> <消息>  私聊指定用户\n"
                    "  /nick <新昵称>  修改自己的昵称\n"
                    "  /passwd     清除自己的密码\n"
                    "  /passwd <新密码>  修改自己的密码\n"
                    "  /quit       退出聊天室\n"
                    "\n  --- 管理员命令 ---\n"
                    "  /passwd <用户名>  清除指定用户的密码\n"
                    "  /passwd <用户名> <新密码>  修改指定用户的密码\n"
                    "  /kick <用户名>  踢出指定用户\n"
                    "  /op <用户名>   添加管理员\n"
                    "  /deop <用户名>  移除管理员\n"
                    "  /stop       关闭服务器\n"
                    "========================================\n";
                safe_send(client_sock, help);
                continue;
            }

            if (msg.rfind("/nick ", 0) == 0) {
                std::string new_name = msg.substr(6);
                if (new_name.empty()) {
                    safe_send(client_sock, "用法: /nick 新昵称");
                    continue;
                }
                if (users.find(new_name) != users.end()) {
                    safe_send(client_sock, "昵称已被占用");
                    continue;
                }
                std::lock_guard<std::mutex> lock(clients_mutex);
                std::string old_name = username;
                users[new_name] = users[old_name];
                users.erase(old_name);
                clients[new_name] = clients[old_name];
                clients.erase(old_name);
                username = new_name;
                std::cout << old_name << " 改名为 " << new_name << "\n";
                broadcast(old_name + " 改名为 " + new_name);
                safe_send(client_sock, "已改名为 " + new_name);
                save_users();
                continue;
            }

            if (msg.rfind("/tell ", 0) == 0) {
                std::string rest = msg.substr(6);
                size_t space = rest.find(' ');
                if (space != std::string::npos) {
                    std::string target = rest.substr(0, space);
                    std::string content = rest.substr(space + 1);
                    std::lock_guard<std::mutex> lock(clients_mutex);
                    if (clients.find(target) != clients.end()) {
                        std::string pm = "[私聊] " + username + ": " + content;
                        safe_send(clients[target], pm);
                        safe_send(client_sock, "已发送给 " + target);
                    } else {
                        safe_send(client_sock, "用户 " + target + " 不在线");
                    }
                } else {
                    safe_send(client_sock, "用法: /tell 用户 消息");
                }
                continue;
            }

            if (msg.rfind("/passwd", 0) == 0) {
                std::string rest = msg.substr(7);
                size_t start = rest.find_first_not_of(' ');
                if (start != std::string::npos) {
                    rest = rest.substr(start);
                } else {
                    rest = "";
                }
                
                if (rest.empty()) {
                    users[username] = "";
                    save_users();
                    safe_send(client_sock, "你的密码已清除");
                    std::cout << username << " 清除了自己的密码\n";
                    continue;
                }
                
                size_t space = rest.find(' ');
                if (space == std::string::npos) {
                    std::string arg = rest;
                    
                    if (is_admin(username)) {
                        if (users.find(arg) == users.end()) {
                            safe_send(client_sock, "用户 " + arg + " 不存在");
                            continue;
                        }
                        users[arg] = "";
                        save_users();
                        safe_send(client_sock, "已清除 " + arg + " 的密码");
                        std::cout << "管理员 " << username << " 清除了 " << arg << " 的密码\n";
                        continue;
                    }
                    
                    users[username] = arg;
                    save_users();
                    safe_send(client_sock, "密码已修改");
                    std::cout << username << " 修改了密码\n";
                    continue;
                }
                
                std::string first = rest.substr(0, space);
                std::string second = rest.substr(space + 1);
                
                if (is_admin(username)) {
                    if (users.find(first) == users.end()) {
                        safe_send(client_sock, "用户 " + first + " 不存在");
                        continue;
                    }
                    users[first] = second;
                    save_users();
                    safe_send(client_sock, "已修改 " + first + " 的密码为: " + second);
                    std::cout << "管理员 " << username << " 修改了 " << first << " 的密码\n";
                    continue;
                }
                
                safe_send(client_sock, "你没有权限修改他人密码");
                continue;
            }

            if (msg.rfind("/op ", 0) == 0 || msg.rfind("/deop ", 0) == 0 || 
                msg == "/stop" || msg.rfind("/kick ", 0) == 0) {
                
                if (!is_admin(username)) {
                    safe_send(client_sock, "你没有权限执行此操作");
                    continue;
                }

                if (msg.rfind("/op ", 0) == 0) {
                    std::string target = msg.substr(4);
                    if (target.empty()) {
                        safe_send(client_sock, "用法: /op 用户名");
                        continue;
                    }
                    
                    // 如果用户不存在，自动创建（默认密码 123456）
                    if (users.find(target) == users.end()) {
                        users[target] = "123456";
                        save_users();
                        std::cout << "📝 自动创建用户: " << target << " (默认密码: 123456)\n";
                        safe_send(client_sock, "用户不存在，已自动创建 (默认密码: 123456)");
                    }
                    
                    bool already = false;
                    for (const auto& name : admin_list) {
                        if (name == target) { already = true; break; }
                    }
                    if (already) {
                        safe_send(client_sock, "用户 " + target + " 已是管理员");
                        continue;
                    }
                    admin_list.push_back(target);
                    save_op_list();
                    std::cout << target << " 被添加为管理员\n";
                    broadcast(target + " 被添加为管理员");
                    safe_send(client_sock, "已添加 " + target + " 为管理员");
                    continue;
                }

                if (msg.rfind("/deop ", 0) == 0) {
                    std::string target = msg.substr(6);
                    if (target.empty()) {
                        safe_send(client_sock, "用法: /deop 用户名");
                        continue;
                    }
                    if (target == username) {
                        safe_send(client_sock, "不能移除自己");
                        continue;
                    }
                    bool found = false;
                    for (auto it = admin_list.begin(); it != admin_list.end(); ++it) {
                        if (*it == target) {
                            admin_list.erase(it);
                            found = true;
                            break;
                        }
                    }
                    if (!found) {
                        safe_send(client_sock, "用户 " + target + " 不是管理员");
                        continue;
                    }
                    save_op_list();
                    std::cout << target << " 被移除管理员\n";
                    broadcast(target + " 被移除管理员");
                    safe_send(client_sock, "已移除 " + target + " 的管理员权限");
                    continue;
                }

                if (msg == "/stop") {
                    safe_send(client_sock, "服务器正在关闭...");
                    broadcast("服务器即将关闭，所有用户断开连接");
                    std::cout << "管理员 " << username << " 关闭了服务器\n";
                    server_running = false;
                    break;
                }

                if (msg.rfind("/kick ", 0) == 0) {
                    std::string target = msg.substr(6);
                    if (target.empty()) {
                        safe_send(client_sock, "用法: /kick 用户名");
                        continue;
                    }
                    if (target == username) {
                        safe_send(client_sock, "不能踢出自己");
                        continue;
                    }
                    SOCKET target_sock = INVALID_SOCKET;
                    bool found = false;
                    {
                        std::lock_guard<std::mutex> lock(clients_mutex);
                        auto it = clients.find(target);
                        if (it != clients.end()) {
                            target_sock = it->second;
                            clients.erase(it);
                            found = true;
                        }
                    }
                    if (found) {
                        safe_send(target_sock, "你被踢出了聊天室");
                        closesocket(target_sock);
                        std::cout << target << " 被踢出\n";
                        broadcast(target + " 被踢出了聊天室");
                        safe_send(client_sock, "已踢出 " + target);
                    } else {
                        safe_send(client_sock, "用户 " + target + " 不在线");
                    }
                    continue;
                }
            }

            safe_send(client_sock, "未知命令，输入 /help 查看帮助");
            continue;
        }

        std::cout << "[" << username << "]: " << msg << std::endl;
        broadcast("[" + username + "]: " + msg);
    }

    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        auto it = clients.find(username);
        if (it != clients.end()) {
            clients.erase(it);
        }
    }
    broadcast(username + " 离开了聊天室");
    std::cout << username << " 离开了聊天室\n";
    closesocket(client_sock);
}

// ============================================
// 服务器控制台
// ============================================

void server_console() {
    while (server_running) {
        std::string cmd = read_console_utf8();
        
        if (cmd == "help") {
            std::cout << "\n========================================\n";
            std::cout << "  服务器控制台命令帮助\n";
            std::cout << "========================================\n";
            std::cout << "  help        显示此帮助信息\n";
            std::cout << "  list        查看在线用户列表\n";
            std::cout << "  kick <用户名>  踢出指定用户\n";
            std::cout << "  op <用户名>   添加管理员\n";
            std::cout << "  deop <用户名>  移除管理员\n";
            std::cout << "  adduser <用户名> <密码>  添加用户\n";
            std::cout << "  deluser <用户名>  删除用户\n";
            std::cout << "  passwd <用户名>  清除指定用户的密码\n";
            std::cout << "  resetpwd <用户名> <新密码>  重置指定用户的密码\n";
            std::cout << "  stop        关闭服务器\n";
            std::cout << "  任意文字     广播消息\n";
            std::cout << "========================================\n\n";
            continue;
        }

        if (cmd == "stop") {
            server_running = false;
            broadcast("服务器已关闭");
            std::cout << "服务器关闭中...\n";
            break;
        }

        if (cmd == "list") {
            std::lock_guard<std::mutex> lock(clients_mutex);
            std::cout << "在线用户: ";
            for (auto& pair : clients) {
                std::cout << pair.first << " ";
            }
            std::cout << "\n";
            continue;
        }

        if (cmd.rfind("kick ", 0) == 0) {
            std::string target = cmd.substr(5);
            size_t start = target.find_first_not_of(' ');
            if (start != std::string::npos) {
                target = target.substr(start);
            } else {
                std::cout << "用法: kick 用户名\n";
                continue;
            }
            size_t end = target.find_last_not_of(' ');
            if (end != std::string::npos) {
                target = target.substr(0, end + 1);
            }
            if (target.empty()) {
                std::cout << "用法: kick 用户名\n";
                continue;
            }
            
            SOCKET target_sock = INVALID_SOCKET;
            bool found = false;
            {
                std::lock_guard<std::mutex> lock(clients_mutex);
                auto it = clients.find(target);
                if (it != clients.end()) {
                    target_sock = it->second;
                    clients.erase(it);
                    found = true;
                }
            }
            if (found) {
                safe_send(target_sock, "你被管理员踢出了聊天室");
                closesocket(target_sock);
                broadcast(target + " 被管理员踢出了聊天室");
                std::cout << target << " 被管理员踢出\n";
            } else {
                std::cout << "用户 " << target << " 不在线\n";
            }
            continue;
        }

        if (cmd.rfind("op ", 0) == 0) {
            std::string target = cmd.substr(3);
            size_t start = target.find_first_not_of(' ');
            if (start != std::string::npos) {
                target = target.substr(start);
            } else {
                std::cout << "用法: op 用户名\n";
                continue;
            }
            size_t end = target.find_last_not_of(' ');
            if (end != std::string::npos) {
                target = target.substr(0, end + 1);
            }
            if (target.empty()) {
                std::cout << "用法: op 用户名\n";
                continue;
            }
            
            // 如果用户不存在，自动创建
            if (users.find(target) == users.end()) {
                users[target] = "123456";
                save_users();
                std::cout << "📝 自动创建用户: " << target << " (默认密码: 123456)\n";
            }
            
            bool already = false;
            for (const auto& name : admin_list) {
                if (name == target) { already = true; break; }
            }
            if (already) {
                std::cout << "用户 " << target << " 已是管理员\n";
                continue;
            }
            admin_list.push_back(target);
            save_op_list();
            std::cout << target << " 被添加为管理员\n";
            broadcast(target + " 被添加为管理员");
            continue;
        }

        if (cmd.rfind("deop ", 0) == 0) {
            std::string target = cmd.substr(5);
            size_t start = target.find_first_not_of(' ');
            if (start != std::string::npos) {
                target = target.substr(start);
            } else {
                std::cout << "用法: deop 用户名\n";
                continue;
            }
            size_t end = target.find_last_not_of(' ');
            if (end != std::string::npos) {
                target = target.substr(0, end + 1);
            }
            if (target.empty()) {
                std::cout << "用法: deop 用户名\n";
                continue;
            }
            
            bool found = false;
            for (auto it = admin_list.begin(); it != admin_list.end(); ++it) {
                if (*it == target) {
                    admin_list.erase(it);
                    found = true;
                    break;
                }
            }
            if (!found) {
                std::cout << "用户 " << target << " 不是管理员\n";
                continue;
            }
            save_op_list();
            std::cout << target << " 被移除管理员\n";
            broadcast(target + " 被移除管理员");
            continue;
        }

        if (cmd.rfind("adduser ", 0) == 0) {
            std::string rest = cmd.substr(8);
            size_t start = rest.find_first_not_of(' ');
            if (start != std::string::npos) {
                rest = rest.substr(start);
            } else {
                std::cout << "用法: adduser 用户名 密码\n";
                continue;
            }
            size_t end = rest.find_last_not_of(' ');
            if (end != std::string::npos) {
                rest = rest.substr(0, end + 1);
            }
            
            size_t space = rest.find(' ');
            if (space == std::string::npos) {
                std::cout << "用法: adduser 用户名 密码\n";
                continue;
            }
            std::string new_user = rest.substr(0, space);
            std::string new_pass = rest.substr(space + 1);
            
            start = new_pass.find_first_not_of(' ');
            if (start != std::string::npos) {
                new_pass = new_pass.substr(start);
            }
            end = new_pass.find_last_not_of(' ');
            if (end != std::string::npos) {
                new_pass = new_pass.substr(0, end + 1);
            }
            
            if (new_user.empty() || new_pass.empty()) {
                std::cout << "用法: adduser 用户名 密码\n";
                continue;
            }
            if (users.find(new_user) != users.end()) {
                std::cout << "用户 " << new_user << " 已存在\n";
                continue;
            }
            users[new_user] = new_pass;
            save_users();
            std::cout << "已添加用户: " << new_user << "\n";
            continue;
        }

        if (cmd.rfind("deluser ", 0) == 0) {
            std::string target = cmd.substr(8);
            size_t start = target.find_first_not_of(' ');
            if (start != std::string::npos) {
                target = target.substr(start);
            } else {
                std::cout << "用法: deluser 用户名\n";
                continue;
            }
            size_t end = target.find_last_not_of(' ');
            if (end != std::string::npos) {
                target = target.substr(0, end + 1);
            }
            if (target.empty()) {
                std::cout << "用法: deluser 用户名\n";
                continue;
            }
            
            auto it = users.find(target);
            if (it == users.end()) {
                std::cout << "用户 " << target << " 不存在\n";
                continue;
            }
            users.erase(it);
            save_users();
            std::cout << "已删除用户: " << target << "\n";
            continue;
        }

        if (cmd.rfind("passwd ", 0) == 0) {
            std::string target = cmd.substr(7);
            size_t start = target.find_first_not_of(' ');
            if (start != std::string::npos) {
                target = target.substr(start);
            } else {
                std::cout << "用法: passwd 用户名\n";
                continue;
            }
            size_t end = target.find_last_not_of(' ');
            if (end != std::string::npos) {
                target = target.substr(0, end + 1);
            }
            if (target.empty()) {
                std::cout << "用法: passwd 用户名\n";
                continue;
            }
            
            auto it = users.find(target);
            if (it == users.end()) {
                std::cout << "用户 " << target << " 不存在\n";
                continue;
            }
            it->second = "";
            save_users();
            std::cout << "已清除 " << target << " 的密码\n";
            broadcast("管理员已清除 " + target + " 的密码");
            continue;
        }

        if (cmd.rfind("resetpwd ", 0) == 0) {
            std::string rest = cmd.substr(8);
            size_t start = rest.find_first_not_of(' ');
            if (start != std::string::npos) {
                rest = rest.substr(start);
            } else {
                std::cout << "用法: resetpwd 用户名 新密码\n";
                continue;
            }
            size_t end = rest.find_last_not_of(' ');
            if (end != std::string::npos) {
                rest = rest.substr(0, end + 1);
            }
            
            size_t space = rest.find(' ');
            if (space == std::string::npos) {
                std::cout << "用法: resetpwd 用户名 新密码\n";
                continue;
            }
            std::string target = rest.substr(0, space);
            std::string new_pwd = rest.substr(space + 1);
            
            start = new_pwd.find_first_not_of(' ');
            if (start != std::string::npos) {
                new_pwd = new_pwd.substr(start);
            }
            end = new_pwd.find_last_not_of(' ');
            if (end != std::string::npos) {
                new_pwd = new_pwd.substr(0, end + 1);
            }
            
            if (target.empty() || new_pwd.empty()) {
                std::cout << "用法: resetpwd 用户名 新密码\n";
                continue;
            }
            auto it = users.find(target);
            if (it == users.end()) {
                std::cout << "用户 " << target << " 不存在\n";
                continue;
            }
            it->second = new_pwd;
            save_users();
            std::cout << "已重置 " << target << " 的密码为: " << new_pwd << "\n";
            broadcast("管理员已重置 " + target + " 的密码");
            continue;
        }

        if (!cmd.empty()) {
            std::cout << "[管理员]: " << cmd << "\n";
            broadcast("[管理员]: " + cmd);
        }
    }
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

    load_users();
    load_op_list();
    load_config();

    std::cout << "========================================\n";
    std::cout << "  聊天室服务器 v3.1\n";
    std::cout << "========================================\n";
    std::cout << "  端口: 8888\n";
    std::cout << "  用户: " << users.size() << " 人\n";
    std::cout << "  管理员: " << admin_list.size() << " 人\n";
    std::cout << "  输入 help 查看命令\n";
    std::cout << "========================================\n";

    SOCKET server_sock = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8888);
    addr.sin_addr.s_addr = INADDR_ANY;
    bind(server_sock, (sockaddr*)&addr, sizeof(addr));
    listen(server_sock, 10);

    std::thread console_thread(server_console);
    console_thread.detach();

    while (server_running) {
        sockaddr_in client_addr;
        int len = sizeof(client_addr);
        SOCKET client_sock = accept(server_sock, (sockaddr*)&client_addr, &len);
        if (client_sock == INVALID_SOCKET) continue;
        std::thread(handle_client, client_sock).detach();
    }

    closesocket(server_sock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}