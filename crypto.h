// crypto.h
#pragma once

#include <string>
#include <vector>

class Crypto {
public:
    static std::string encrypt(const std::string& plaintext, const std::string& key) {
        if (key.empty() || plaintext.empty()) return plaintext;
        std::string result = plaintext;
        for (size_t i = 0; i < result.size(); ++i) {
            result[i] = result[i] ^ key[i % key.size()];
        }
        return base64_encode(result);
    }
    
    static std::string decrypt(const std::string& ciphertext, const std::string& key) {
        if (key.empty() || ciphertext.empty()) return ciphertext;
        std::string data = base64_decode(ciphertext);
        std::string result = data;
        for (size_t i = 0; i < result.size(); ++i) {
            result[i] = result[i] ^ key[i % key.size()];
        }
        return result;
    }
    
private:
    static std::string base64_encode(const std::string& data) {
        static const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string result;
        int i = 0, j = 0;
        unsigned char char_array_3[3], char_array_4[4];
        for (char c : data) {
            char_array_3[i++] = c;
            if (i == 3) {
                char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
                char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
                char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
                char_array_4[3] = char_array_3[2] & 0x3f;
                for (i = 0; i < 4; i++) result += chars[char_array_4[i]];
                i = 0;
            }
        }
        if (i) {
            for (j = i; j < 3; j++) char_array_3[j] = '\0';
            char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
            char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
            char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
            char_array_4[3] = char_array_3[2] & 0x3f;
            for (j = 0; j < i + 1; j++) result += chars[char_array_4[j]];
            while (i++ < 3) result += '=';
        }
        return result;
    }
    
    static std::string base64_decode(const std::string& data) {
        static const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string result;
        int i = 0, j = 0;
        unsigned char char_array_4[4], char_array_3[3];
        for (char c : data) {
            if (c == '=') break;
            if (c == '\n' || c == '\r') continue;
            size_t pos = chars.find(c);
            if (pos == std::string::npos) continue;
            char_array_4[i++] = pos;
            if (i == 4) {
                char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
                char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
                char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];
                for (i = 0; i < 3; i++) result += char_array_3[i];
                i = 0;
            }
        }
        if (i) {
            for (j = i; j < 4; j++) char_array_4[j] = 0;
            char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
            char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
            char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];
            for (j = 0; j < i - 1; j++) result += char_array_3[j];
        }
        return result;
    }
};