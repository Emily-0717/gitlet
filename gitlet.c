#include "gitlet.h"     // 包含接口定义（必须放在最前面）
#include <unistd.h>     // 用于系统调用
#include <errno.h>      // 用于错误处理

#ifdef _WIN32
#include <direct.h>     // Windows 下的 _mkdir
#endif

// ==================== 实现文件 ====================
// 本文件实现 gitlet.h 中声明的全部函数。
// 按《C-Gitlet 实现步骤》的顺序分阶段补充：
//   第三阶段：工具函数（哈希、文件读写、目录创建等）
//   第四阶段：初始化仓库
//   第五阶段：添加与提交
//   后续阶段：日志、状态、分支、合并、远程等

/* ==================== 第三阶段：工具函数 ==================== */

// 简化的哈希函数（实际Git使用SHA-1，这里简化处理）
// 使用 djb2 算法：hash = hash * 33 + c，输出 8 位十六进制字符串
void computeHash(const char* str, char* output) {
    if (str == NULL || output == NULL) {
        return;
    }

    unsigned long hash = 5381;
    const unsigned char* s = (const unsigned char*)str;

    while (*s != '\0') {
        hash = ((hash << 5) + hash) + *s;  // hash * 33 + c
        s++;
    }

    // 只保留低 32 位，保证不同平台上都是固定的 8 位十六进制
    // （Windows 的 long 是 32 位，Linux 是 64 位，不截断会导致两边哈希不一致）
    hash &= 0xFFFFFFFFUL;

    // 先把输出清零，避免调用方拿到未初始化的尾部字节
    memset(output, 0, HASH_LEN + 1);
    sprintf(output, "%08lx", hash);
}

// 读取文件内容：返回实际读取的字节数，失败返回 -1
int readFileContent(const char* filepath, char* content, size_t max_size) {
    if (filepath == NULL || content == NULL || max_size < 2) {
        return -1;
    }

    // 用二进制模式读取，避免 Windows 把 \r\n 自动转成 \n 导致内容与文件不一致
    FILE* file = fopen(filepath, "rb");
    if (file == NULL) {
        return -1;
    }

    // 预留一个字节放 '\0'
    size_t read_size = fread(content, 1, max_size - 1, file);
    content[read_size] = '\0';

    fclose(file);
    return (int)read_size;
}

// 写入文件内容：成功返回 0，失败返回 -1
int writeFileContent(const char* filepath, const char* content, size_t size) {
    if (filepath == NULL || content == NULL) {
        return -1;
    }

    // 二进制模式写入，避免 Windows 把 \n 转成 \r\n 污染文件内容
    FILE* file = fopen(filepath, "wb");
    if (file == NULL) {
        return -1;
    }

    size_t written = fwrite(content, 1, size, file);
    fclose(file);

    return (written == size) ? 0 : -1;
}

// 检查文件（或目录）是否存在
// 用 stat 而不是 fopen：fopen 对目录一律失败，会误判 .gitlet 这类目录不存在
bool fileExists(const char* filepath) {
    if (filepath == NULL) {
        return false;
    }

    struct stat st;
    return stat(filepath, &st) == 0;
}

// 复制文件：成功返回 0，失败返回 -1
int copyFile(const char* src, const char* dst) {
    if (src == NULL || dst == NULL) {
        return -1;
    }

    FILE* src_file = fopen(src, "rb");
    if (src_file == NULL) {
        return -1;
    }

    FILE* dst_file = fopen(dst, "wb");
    if (dst_file == NULL) {
        fclose(src_file);
        return -1;
    }

    char buffer[8192];
    size_t bytes;
    int ok = 1;

    while ((bytes = fread(buffer, 1, sizeof(buffer), src_file)) > 0) {
        if (fwrite(buffer, 1, bytes, dst_file) != bytes) {
            ok = 0;  // 写盘失败（磁盘满等）
            break;
        }
    }

    // 读出错也要判失败，否则会复制出半个文件却返回成功
    if (ferror(src_file)) {
        ok = 0;
    }

    fclose(src_file);
    fclose(dst_file);

    if (!ok) {
        remove(dst);  // 失败时清掉残缺的目标文件
        return -1;
    }

    return 0;
}

// 创建目录（如果不存在）：成功或已存在返回 0，失败返回 -1
int createDirectory(const char* dirpath) {
    if (dirpath == NULL) {
        return -1;
    }

#ifdef _WIN32
    int result = _mkdir(dirpath);
#else
    int result = mkdir(dirpath, 0755);
#endif

    if (result == 0) {
        return 0;
    }

    // 目录已存在也视为成功（初始化时多次调用同一条路径不会报错）
    if (errno == EEXIST) {
        return 0;
    }

    return -1;
}
