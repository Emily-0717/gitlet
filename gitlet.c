#include "gitlet.h"     // 包含接口定义（必须放在最前面）
#include <unistd.h>     // 用于系统调用
#include <errno.h>      // 用于错误处理

#ifdef _WIN32
#include <direct.h>     // Windows 下的 _mkdir
#endif

// ==================== 实现文件 ====================
// 按《C-Gitlet 实现步骤》的顺序分阶段补充实现。
//
// 组织原则（单一职责）：
//   1. 内部静态辅助函数：只做一件小事、可被多处复用，不写进 gitlet.h
//   2. 对外接口函数：一个函数对应一件对外承诺的功能，内部只负责编排辅助函数
//   3. 命名规则：static 的辅助函数用动词短语（statPath / copyStream），
//      对外函数保持与接口一致的名字

/* ==================== 内部静态辅助函数 ==================== */
// 这些函数只在 gitlet.c 内部使用，不属于对外接口，因此不放进 gitlet.h

// 取文件状态：拿到信息返回 true，路径不存在或出错返回 false
static bool statPath(const char* path, struct stat* info) {
    if (path == NULL || info == NULL) {
        return false;
    }
    return stat(path, info) == 0;
}

// 路径是否是一个已存在的目录（fileExists 无法区分文件和目录，这里补齐）
static bool directoryExists(const char* path) {
    struct stat info;
    if (!statPath(path, &info)) {
        return false;
    }
    return S_ISDIR(info.st_mode) ? true : false;
}

// 纯计算：djb2 哈希值（hash = hash * 33 + c），不做任何字符串格式化
static unsigned long computeDjb2(const char* str) {
    unsigned long hash = 5381;
    const unsigned char* s = (const unsigned char*)str;

    while (*s != '\0') {
        hash = ((hash << 5) + hash) + *s;  // hash * 33 + c
        s++;
    }

    // 只保留低 32 位，保证不同平台上都是固定的 8 位十六进制
    // （Windows 的 long 是 32 位，Linux 是 64 位，不截断会导致两边哈希不一致）
    return hash & 0xFFFFFFFFUL;
}

// 纯格式化：把 32 位哈希值写成 8 位十六进制字符串
static void formatHashHex(unsigned long hash, char* output) {
    // 先清零，避免调用方拿到未初始化的尾部字节
    memset(output, 0, HASH_LEN + 1);
    sprintf(output, "%08lx", hash);
}

// 把已打开的两个文件流之间的数据搬完：成功返回 0，读写失败返回 -1
static int copyStream(FILE* src, FILE* dst) {
    char buffer[8192];
    size_t bytes;

    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            return -1;  // 写盘失败（磁盘满等）
        }
    }

    if (ferror(src)) {
        return -1;  // 读出错也要判失败，否则会复制出半个文件却报成功
    }

    return 0;
}

/* ==================== 第三阶段：工具函数（对外接口） ==================== */

// 简化的哈希函数（实际Git使用SHA-1，这里简化处理）
// 只负责编排：先算哈希值，再格式化
void computeHash(const char* str, char* output) {
    if (str == NULL || output == NULL) {
        return;
    }

    formatHashHex(computeDjb2(str), output);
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
    struct stat info;
    return statPath(filepath, &info);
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

    int result = copyStream(src_file, dst_file);

    fclose(src_file);
    fclose(dst_file);

    if (result != 0) {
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

    // 已存在就不再调用系统函数，创建与判断分成两件事
    if (directoryExists(dirpath)) {
        return 0;
    }

#ifdef _WIN32
    int result = _mkdir(dirpath);
#else
    int result = mkdir(dirpath, 0755);
#endif

    if (result == 0) {
        return 0;
    }

    // 并发场景下可能刚好被别人建好，EEXIST 且确实是目录才算成功；
    // 若同名的是普通文件，仍要报错（否则后续写文件会莫名失败）
    if (errno == EEXIST && directoryExists(dirpath)) {
        return 0;
    }

    return -1;
}
