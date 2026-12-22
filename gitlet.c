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

/* ==================== 序列化（最小实现） ==================== */
// 职责：只负责「结构体 ↔ 文件」的转换，不掺任何业务判断。
// 第五阶段会按文档补齐完整版本（含 Blob 的存取），这里的格式保持纯文本、易读易调。

// 拼接提交文件的路径：.gitlet/commits/<hash>
static int commitFilePath(const char* hash, char* output, size_t size) {
    if (hash == NULL || output == NULL || size == 0) {
        return -1;
    }
    snprintf(output, size, "%s/%s", COMMITS_DIR, hash);
    return 0;
}

// 拼接分支文件的路径：.gitlet/branches/<name>
static int branchFilePath(const char* name, char* output, size_t size) {
    if (name == NULL || output == NULL || size == 0) {
        return -1;
    }
    snprintf(output, size, "%s/%s", BRANCHES_DIR, name);
    return 0;
}

// 保存提交到 .gitlet/commits/<hash>：成功返回 0，失败返回 -1
// 直接流式写入，不拼接整块大缓冲区（Commit 有 290 KB，放栈上会爆）
int saveCommit(const Commit* commit) {
    if (commit == NULL || commit->hash[0] == '\0') {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (commitFilePath(commit->hash, path, sizeof(path)) != 0) {
        return -1;
    }

    FILE* file = fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }

    fprintf(file, "hash %s\n", commit->hash);
    fprintf(file, "parent %s\n", commit->parent_hash);
    fprintf(file, "merge %s\n", commit->merge_parent_hash);
    fprintf(file, "message %s\n", commit->message);
    fprintf(file, "time %ld\n", (long)commit->timestamp);
    fprintf(file, "files %d\n", commit->file_count);

    for (int i = 0; i < commit->file_count && i < MAX_FILES; i++) {
        fprintf(file, "%s %s\n", commit->file_hashes[i], commit->files[i]);
    }

    fclose(file);
    return 0;
}

// 保存分支到 .gitlet/branches/<name>：成功返回 0，失败返回 -1
int saveBranch(const Branch* branch) {
    if (branch == NULL || branch->name[0] == '\0') {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (branchFilePath(branch->name, path, sizeof(path)) != 0) {
        return -1;
    }

    return writeFileContent(path, branch->head_commit, strlen(branch->head_commit));
}

// 保存暂存区到 .gitlet/staging/staging.txt：成功返回 0，失败返回 -1
int saveStagingArea(const StagingArea* staging) {
    if (staging == NULL) {
        return -1;
    }

    char path[MAX_PATH_LEN];
    snprintf(path, sizeof(path), "%s/staging.txt", STAGING_DIR);

    FILE* file = fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }

    fprintf(file, "added %d\n", staging->added_count);
    for (int i = 0; i < staging->added_count && i < MAX_FILES; i++) {
        fprintf(file, "%s %s\n", staging->added_hashes[i], staging->added_files[i]);
    }

    fprintf(file, "removed %d\n", staging->removed_count);
    for (int i = 0; i < staging->removed_count && i < MAX_FILES; i++) {
        fprintf(file, "%s\n", staging->removed_files[i]);
    }

    fclose(file);
    return 0;
}

/* ==================== 第四阶段：初始化仓库 ==================== */

// 建 .gitlet 及其五个子目录：成功返回 0，失败返回 -1
static int createRepoDirectories(void) {
    // 用数组遍历，避免六行重复代码；子目录全在 .gitlet 之下，创建顺序无依赖
    const char* dirs[] = {
        GITLET_DIR,
        COMMITS_DIR,
        BLOBS_DIR,
        BRANCHES_DIR,
        STAGING_DIR,
        REMOTES_DIR
    };

    int count = (int)(sizeof(dirs) / sizeof(dirs[0]));
    for (int i = 0; i < count; i++) {
        if (createDirectory(dirs[i]) != 0) {
            printf("创建目录 %s 失败！\n", dirs[i]);
            return -1;
        }
    }

    return 0;
}

// 生成并保存初始提交（hash 与两个父指针都是 00000000）：成功返回 0
static int createInitialCommit(void) {
    // static：Commit 约 290 KB，放栈上在 Windows 下会直接溢出
    static Commit initial_commit;

    memset(&initial_commit, 0, sizeof(initial_commit));
    strcpy(initial_commit.hash, "00000000");
    strcpy(initial_commit.parent_hash, "00000000");
    strcpy(initial_commit.merge_parent_hash, "00000000");
    strcpy(initial_commit.message, "initial commit");
    initial_commit.timestamp = time(NULL);
    initial_commit.file_count = 0;

    return saveCommit(&initial_commit);
}

// 创建 master 分支并登记到 branches.txt：成功返回 0
static int createMasterBranch(void) {
    Branch master;
    memset(&master, 0, sizeof(master));
    strcpy(master.name, "master");
    strcpy(master.head_commit, "00000000");

    if (saveBranch(&master) != 0) {
        return -1;
    }

    // branches.txt 记录已有的分支名，一行一个
    return writeFileContent(BRANCHES_FILE, "master\n", strlen("master\n"));
}

// 让 HEAD 指向指定分支：成功返回 0
static int writeHead(const char* branch_name) {
    if (branch_name == NULL) {
        return -1;
    }
    return writeFileContent(HEAD_FILE, branch_name, strlen(branch_name));
}

// 清空暂存区文件：成功返回 0
static int initStagingAreaFile(void) {
    // static：StagingArea 约 540 KB，同样不能放栈上
    static StagingArea staging;

    memset(&staging, 0, sizeof(staging));
    staging.added_count = 0;
    staging.removed_count = 0;

    return saveStagingArea(&staging);
}

// 初始化 Gitlet 仓库：成功返回 0，失败返回 -1
int gitletInit(void) {
    // 1. 已经初始化过就拒绝
    if (directoryExists(GITLET_DIR)) {
        printf("Gitlet仓库已经初始化！\n");
        return -1;
    }

    // 2. 目录结构
    if (createRepoDirectories() != 0) {
        printf("创建.gitlet目录失败！\n");
        return -1;
    }

    // 3. 初始提交 + master 分支
    if (createInitialCommit() != 0) {
        printf("创建初始提交失败！\n");
        return -1;
    }
    if (createMasterBranch() != 0) {
        printf("创建master分支失败！\n");
        return -1;
    }

    // 4. HEAD 指向 master
    if (writeHead("master") != 0) {
        printf("写入HEAD失败！\n");
        return -1;
    }

    // 5. 暂存区
    if (initStagingAreaFile() != 0) {
        printf("初始化暂存区失败！\n");
        return -1;
    }

    printf("Gitlet仓库初始化成功！\n");
    return 0;
}
