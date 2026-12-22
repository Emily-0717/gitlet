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

// 纯计算：把 str 续接到已有的 djb2 哈希值上（hash = hash * 33 + c）
// 拆成「续接」而不是「一次算完」，是为了让多个片段能串成一次哈希，不用拼接大缓冲区
static unsigned long extendDjb2(unsigned long seed, const char* str) {
    unsigned long hash = seed;
    const unsigned char* s = (const unsigned char*)str;

    while (*s != '\0') {
        hash = ((hash << 5) + hash) + *s;  // hash * 33 + c
        s++;
    }

    return hash;
}

// 纯计算：djb2 哈希值（hash = hash * 33 + c），不做任何字符串格式化
static unsigned long computeDjb2(const char* str) {
    // 只保留低 32 位，保证不同平台上都是固定的 8 位十六进制
    // （Windows 的 long 是 32 位，Linux 是 64 位，不截断会导致两边哈希不一致）
    return extendDjb2(5381UL, str) & 0xFFFFFFFFUL;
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

/* ==================== 序列化层 ==================== */
// 职责：只负责「结构体 ↔ 文件」的转换，不掺任何业务判断。
// 格式统一为纯文本 + 一行一个字段，便于 cat 直接查看和排查。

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

// 拼接 blob 文件的路径：.gitlet/blobs/<hash>
static int blobFilePath(const char* hash, char* output, size_t size) {
    if (hash == NULL || output == NULL || size == 0) {
        return -1;
    }
    snprintf(output, size, "%s/%s", BLOBS_DIR, hash);
    return 0;
}

// 拼接暂存区文件的路径：.gitlet/staging/staging.txt
static int stagingFilePath(char* output, size_t size) {
    if (output == NULL || size == 0) {
        return -1;
    }
    snprintf(output, size, "%s/staging.txt", STAGING_DIR);
    return 0;
}

// 去掉字符串末尾的换行（\n 或 \r\n）：只做这一件事
static void stripNewline(char* line) {
    size_t length = strlen(line);
    while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r')) {
        line[--length] = '\0';
    }
}

// 从文件流读一行并去掉换行：成功返回 true，读到末尾返回 false
static bool readLineTo(FILE* file, char* buffer, int size) {
    if (file == NULL || buffer == NULL || size <= 1) {
        return false;
    }
    if (fgets(buffer, size, file) == NULL) {
        return false;
    }
    stripNewline(buffer);
    return true;
}

// 保存提交到 .gitlet/commits/<hash>：成功返回 0，失败返回 -1
// 按文档格式逐行写：hash / parent / merge / message / 时间戳 / 文件数 / 每个文件
// 直接流式写入，不拼接整块缓冲区（Commit 有 290 KB，拼串会溢出，放栈上会爆）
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

    fprintf(file, "%s\n", commit->hash);
    fprintf(file, "%s\n", commit->parent_hash);
    fprintf(file, "%s\n", commit->merge_parent_hash);
    fprintf(file, "%s\n", commit->message);
    fprintf(file, "%ld\n", (long)commit->timestamp);
    fprintf(file, "%d\n", commit->file_count);

    for (int i = 0; i < commit->file_count && i < MAX_FILES; i++) {
        fprintf(file, "%s %s\n", commit->files[i], commit->file_hashes[i]);
    }

    fclose(file);
    return 0;
}

// 从 .gitlet/commits/<hash> 加载提交：成功返回 0，失败返回 -1
// 与 saveCommit 严格对称；每行都校验，避免半截文件被当成正常提交
int loadCommit(const char* hash, Commit* commit) {
    if (hash == NULL || commit == NULL) {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (commitFilePath(hash, path, sizeof(path)) != 0) {
        return -1;
    }
    if (!fileExists(path)) {
        return -1;
    }

    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return -1;
    }

    memset(commit, 0, sizeof(*commit));

    // 一行的最大长度：路径 256 + 空格 + 哈希 41，留出余量取 512
    char line[MAX_PATH_LEN + HASH_LEN + 8];
    bool ok = true;

    ok = ok && readLineTo(file, line, sizeof(line));
    if (ok) {
        strncpy(commit->hash, line, HASH_LEN);
    }

    ok = ok && readLineTo(file, line, sizeof(line));
    if (ok) {
        strncpy(commit->parent_hash, line, HASH_LEN);
    }

    ok = ok && readLineTo(file, line, sizeof(line));
    if (ok) {
        strncpy(commit->merge_parent_hash, line, HASH_LEN);
    }

    ok = ok && readLineTo(file, line, sizeof(line));
    if (ok) {
        strncpy(commit->message, line, MAX_MESSAGE_LEN - 1);
    }

    ok = ok && readLineTo(file, line, sizeof(line));
    if (ok) {
        commit->timestamp = (time_t)atol(line);
    }

    ok = ok && readLineTo(file, line, sizeof(line));
    if (ok) {
        commit->file_count = atoi(line);
        if (commit->file_count < 0 || commit->file_count > MAX_FILES) {
            ok = false;
        }
    }

    for (int i = 0; ok && i < commit->file_count; i++) {
        if (!readLineTo(file, line, sizeof(line))) {
            ok = false;
            break;
        }
        // 路径里可能含空格，按「最后一个空格」切分：前段是路径，后段是哈希
        char* separator = strrchr(line, ' ');
        if (separator == NULL) {
            ok = false;
            break;
        }
        *separator = '\0';
        strncpy(commit->files[i], line, MAX_PATH_LEN - 1);
        strncpy(commit->file_hashes[i], separator + 1, HASH_LEN);
    }

    fclose(file);

    if (!ok) {
        return -1;
    }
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
    if (stagingFilePath(path, sizeof(path)) != 0) {
        return -1;
    }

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

// 从 .gitlet/staging/staging.txt 加载暂存区：成功返回 0，失败返回 -1
int loadStagingArea(StagingArea* staging) {
    if (staging == NULL) {
        return -1;
    }

    memset(staging, 0, sizeof(*staging));

    char path[MAX_PATH_LEN];
    if (stagingFilePath(path, sizeof(path)) != 0) {
        return -1;
    }

    // 暂存区文件不存在时视作「空暂存区」，不算错误
    if (!fileExists(path)) {
        return 0;
    }

    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return -1;
    }

    char line[MAX_PATH_LEN + HASH_LEN + 8];

    // 第一段：added <数量> 之后跟若干条「哈希 路径」
    if (!readLineTo(file, line, sizeof(line))) {
        fclose(file);
        return -1;
    }
    staging->added_count = atoi(line + strlen("added"));
    if (staging->added_count < 0 || staging->added_count > MAX_FILES) {
        fclose(file);
        return -1;
    }

    for (int i = 0; i < staging->added_count; i++) {
        if (!readLineTo(file, line, sizeof(line))) {
            fclose(file);
            return -1;
        }
        char* separator = strchr(line, ' ');
        if (separator == NULL) {
            fclose(file);
            return -1;
        }
        *separator = '\0';
        strncpy(staging->added_hashes[i], line, HASH_LEN);
        strncpy(staging->added_files[i], separator + 1, MAX_PATH_LEN - 1);
    }

    // 第二段：removed <数量> 之后跟若干条路径（路径可能含空格，整行都是路径）
    if (!readLineTo(file, line, sizeof(line))) {
        fclose(file);
        return -1;
    }
    staging->removed_count = atoi(line + strlen("removed"));
    if (staging->removed_count < 0 || staging->removed_count > MAX_FILES) {
        fclose(file);
        return -1;
    }

    for (int i = 0; i < staging->removed_count; i++) {
        if (!readLineTo(file, line, sizeof(line))) {
            fclose(file);
            return -1;
        }
        strncpy(staging->removed_files[i], line, MAX_PATH_LEN - 1);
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

/* ==================== 第五阶段：添加与提交 ==================== */

// ---------- 5.1 保存 Blob：以内容哈希为文件名，天然去重 ----------
int saveBlob(const Blob* blob) {
    if (blob == NULL || blob->hash[0] == '\0') {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (blobFilePath(blob->hash, path, sizeof(path)) != 0) {
        return -1;
    }

    // 内容寻址：同样的内容哈希必然相同，已存在就不用再写一遍
    if (fileExists(path)) {
        return 0;
    }

    return writeFileContent(path, blob->content, blob->size);
}

// ---------- 5.2 加载 Blob ----------
int loadBlob(const char* hash, Blob* blob) {
    if (hash == NULL || blob == NULL) {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (blobFilePath(hash, path, sizeof(path)) != 0) {
        return -1;
    }
    if (!fileExists(path)) {
        return -1;
    }

    memset(blob, 0, sizeof(*blob));
    strncpy(blob->hash, hash, HASH_LEN);

    int size = readFileContent(path, blob->content, sizeof(blob->content));
    if (size < 0) {
        return -1;
    }

    blob->size = (size_t)size;
    return 0;
}

/* ---------- 暂存区条目操作 ----------
 * 这一组只动内存里的 StagingArea，不读写文件、不打印，方便被 add/rm 复用 */
// 在「添加列表」里按路径查找：找到返回下标，没有返回 -1
static int findAddedIndex(const StagingArea* staging, const char* filepath) {
    for (int i = 0; i < staging->added_count; i++) {
        if (strcmp(staging->added_files[i], filepath) == 0) {
            return i;
        }
    }
    return -1;
}

// 在「移除列表」里按路径查找：找到返回下标，没有返回 -1
static int findRemovedIndex(const StagingArea* staging, const char* filepath) {
    for (int i = 0; i < staging->removed_count; i++) {
        if (strcmp(staging->removed_files[i], filepath) == 0) {
            return i;
        }
    }
    return -1;
}

// 删除「移除列表」中的第 index 条（后面的整体前移）：成功返回 0
static int eraseRemovedAt(StagingArea* staging, int index) {
    if (index < 0 || index >= staging->removed_count) {
        return -1;
    }
    for (int i = index; i < staging->removed_count - 1; i++) {
        strcpy(staging->removed_files[i], staging->removed_files[i + 1]);
    }
    staging->removed_count--;
    memset(staging->removed_files[staging->removed_count], 0, MAX_PATH_LEN);
    return 0;
}

// 把「路径 + 哈希」写进添加列表：已存在则更新哈希，不存在则追加
// 返回 1 表示新增，0 表示更新，-1 表示失败（暂存区满）
static int upsertAdded(StagingArea* staging, const char* filepath, const char* hash) {
    int index = findAddedIndex(staging, filepath);
    if (index >= 0) {
        strncpy(staging->added_hashes[index], hash, HASH_LEN);
        staging->added_hashes[index][HASH_LEN] = '\0';
        return 0;
    }

    if (staging->added_count >= MAX_FILES) {
        return -1;
    }

    strncpy(staging->added_files[staging->added_count], filepath, MAX_PATH_LEN - 1);
    strncpy(staging->added_hashes[staging->added_count], hash, HASH_LEN);
    staging->added_hashes[staging->added_count][HASH_LEN] = '\0';
    staging->added_count++;
    return 1;
}

// 把工作区文件读进来并算哈希：成功返回 0，读不了返回 -1
// （只做「文件 → Blob」，不碰暂存区，也不打印）
static int readFileAsBlob(const char* filepath, Blob* blob) {
    memset(blob, 0, sizeof(*blob));

    int size = readFileContent(filepath, blob->content, sizeof(blob->content));
    if (size < 0) {
        return -1;
    }
    blob->size = (size_t)size;

    computeHash(blob->content, blob->hash);
    return 0;
}

// ---------- 5.3 添加文件到暂存区 ----------
int gitletAdd(const char* filepath) {
    if (filepath == NULL || filepath[0] == '\0') {
        return -1;
    }

    if (!fileExists(filepath)) {
        printf("文件不存在: %s\n", filepath);
        return -1;
    }

    // 1. 读文件 → 算哈希 → 存 blob（内容重复时自动跳过）
    static Blob blob;
    if (readFileAsBlob(filepath, &blob) != 0) {
        printf("读取文件失败: %s\n", filepath);
        return -1;
    }
    if (saveBlob(&blob) != 0) {
        printf("保存文件内容失败: %s\n", filepath);
        return -1;
    }

    // 2. 载入暂存区
    static StagingArea staging;
    if (loadStagingArea(&staging) != 0) {
        printf("加载暂存区失败！\n");
        return -1;
    }

    // 3. 写入添加列表（更新 or 追加）
    int action = upsertAdded(&staging, filepath, blob.hash);
    if (action < 0) {
        printf("暂存区已满！\n");
        return -1;
    }

    // 4. 若同一路径也在移除列表里，说明是「删了又加回来」，撤销那条移除记录
    int removed_index = findRemovedIndex(&staging, filepath);
    if (removed_index >= 0) {
        eraseRemovedAt(&staging, removed_index);
    }

    if (saveStagingArea(&staging) != 0) {
        printf("保存暂存区失败！\n");
        return -1;
    }

    if (action == 0) {
        printf("文件已更新到暂存区: %s\n", filepath);
    } else {
        printf("文件已添加到暂存区: %s\n", filepath);
    }
    return 0;
}

/* ---------- 5.6 的零件：提交内容组装 ---------- */

// 暂存区是否为空：空则没有东西可提交
static bool isStagingEmpty(const StagingArea* staging) {
    return (staging->added_count == 0 && staging->removed_count == 0);
}

// 继承父提交的文件清单：成功返回 0，父提交文件数越界返回 -1
static int inheritFiles(Commit* target, const Commit* parent) {
    if (parent->file_count < 0 || parent->file_count > MAX_FILES) {
        return -1;
    }

    target->file_count = parent->file_count;
    for (int i = 0; i < parent->file_count; i++) {
        strcpy(target->files[i], parent->files[i]);
        strcpy(target->file_hashes[i], parent->file_hashes[i]);
    }
    return 0;
}

// 应用「添加/修改」：同名覆盖哈希，新路径追加：成功返回 0，文件数超限返回 -1
static int applyAddedChanges(Commit* commit, const StagingArea* staging) {
    for (int i = 0; i < staging->added_count; i++) {
        const char* path = staging->added_files[i];
        const char* hash = staging->added_hashes[i];

        int found = -1;
        for (int j = 0; j < commit->file_count; j++) {
            if (strcmp(commit->files[j], path) == 0) {
                found = j;
                break;
            }
        }

        if (found >= 0) {
            strncpy(commit->file_hashes[found], hash, HASH_LEN);
            commit->file_hashes[found][HASH_LEN] = '\0';
        } else {
            if (commit->file_count >= MAX_FILES) {
                return -1;
            }
            strncpy(commit->files[commit->file_count], path, MAX_PATH_LEN - 1);
            strncpy(commit->file_hashes[commit->file_count], hash, HASH_LEN);
            commit->file_hashes[commit->file_count][HASH_LEN] = '\0';
            commit->file_count++;
        }
    }
    return 0;
}

// 应用「删除」：把路径从文件清单里摘掉，后面的整体前移：成功返回 0
static int applyRemovedChanges(Commit* commit, const StagingArea* staging) {
    for (int i = 0; i < staging->removed_count; i++) {
        for (int j = 0; j < commit->file_count; j++) {
            if (strcmp(commit->files[j], staging->removed_files[i]) != 0) {
                continue;
            }
            for (int k = j; k < commit->file_count - 1; k++) {
                strcpy(commit->files[k], commit->files[k + 1]);
                strcpy(commit->file_hashes[k], commit->file_hashes[k + 1]);
            }
            commit->file_count--;
            memset(commit->files[commit->file_count], 0, MAX_PATH_LEN);
            memset(commit->file_hashes[commit->file_count], 0, HASH_LEN + 1);
            break;
        }
    }
    return 0;
}

// 计算提交哈希：把父哈希、消息、时间戳、全部文件条目依次续接成一次 djb2
// 用增量算法而不是 sprintf 拼大字符串——1000 个文件拼起来会超过 300 KB
static void buildCommitHash(Commit* commit) {
    char stamp[32];
    snprintf(stamp, sizeof(stamp), "%ld", (long)commit->timestamp);

    unsigned long hash = 5381UL;
    hash = extendDjb2(hash, commit->parent_hash);
    hash = extendDjb2(hash, commit->merge_parent_hash);
    hash = extendDjb2(hash, commit->message);
    hash = extendDjb2(hash, stamp);

    for (int i = 0; i < commit->file_count; i++) {
        hash = extendDjb2(hash, commit->files[i]);
        hash = extendDjb2(hash, commit->file_hashes[i]);
    }

    formatHashHex(hash & 0xFFFFFFFFUL, commit->hash);
}

// 读出 HEAD 指向的分支名：成功返回 0，失败返回 -1
static int readHeadBranch(char* output, size_t size) {
    char buffer[MAX_BRANCH_NAME_LEN];
    int length = readFileContent(HEAD_FILE, buffer, sizeof(buffer) - 1);
    if (length < 0) {
        return -1;
    }
    buffer[length] = '\0';
    stripNewline(buffer);

    if (buffer[0] == '\0') {
        return -1;
    }

    snprintf(output, size, "%s", buffer);
    return 0;
}

// 加载分支：成功返回 0，失败返回 -1
int loadBranch(const char* branch_name, Branch* branch) {
    if (branch_name == NULL || branch == NULL) {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (branchFilePath(branch_name, path, sizeof(path)) != 0) {
        return -1;
    }
    if (!fileExists(path)) {
        return -1;
    }

    memset(branch, 0, sizeof(*branch));
    strncpy(branch->name, branch_name, MAX_BRANCH_NAME_LEN - 1);

    char buffer[HASH_LEN + 8];
    int length = readFileContent(path, buffer, sizeof(buffer) - 1);
    if (length < 0) {
        return -1;
    }
    buffer[length] = '\0';
    stripNewline(buffer);

    strncpy(branch->head_commit, buffer, HASH_LEN);
    return 0;
}

// 取当前分支 HEAD 指向的提交哈希：成功返回 0，失败返回 -1
int getHeadCommitHash(char* hash) {
    if (hash == NULL) {
        return -1;
    }

    char branch_name[MAX_BRANCH_NAME_LEN];
    if (readHeadBranch(branch_name, sizeof(branch_name)) != 0) {
        return -1;
    }

    static Branch branch;   // Branch 很小，static 只为风格统一
    if (loadBranch(branch_name, &branch) != 0) {
        return -1;
    }

    snprintf(hash, HASH_LEN + 1, "%s", branch.head_commit);
    return 0;
}

// 把分支指向新的提交：成功返回 0，失败返回 -1
int updateBranchHead(const char* branch_name, const char* commit_hash) {
    if (branch_name == NULL || commit_hash == NULL) {
        return -1;
    }

    Branch branch;
    memset(&branch, 0, sizeof(branch));
    strncpy(branch.name, branch_name, MAX_BRANCH_NAME_LEN - 1);
    strncpy(branch.head_commit, commit_hash, HASH_LEN);

    return saveBranch(&branch);
}

// ---------- 5.6 提交 ----------
int gitletCommit(const char* message) {
    if (message == NULL || message[0] == '\0') {
        printf("提交信息不能为空！\n");
        return -1;
    }

    // 1. 暂存区为空就别建空提交
    static StagingArea staging;
    if (loadStagingArea(&staging) != 0) {
        printf("加载暂存区失败！\n");
        return -1;
    }
    if (isStagingEmpty(&staging)) {
        printf("暂存区为空，没有需要提交的内容！\n");
        return -1;
    }

    // 2. 拿到父提交（当前分支 HEAD）
    char head_hash[HASH_LEN + 1];
    if (getHeadCommitHash(head_hash) != 0) {
        printf("获取当前HEAD失败，请确认仓库已初始化！\n");
        return -1;
    }

    // Commit 约 290 KB，两个一起放栈上会爆，统一用 static
    static Commit parent_commit;
    if (loadCommit(head_hash, &parent_commit) != 0) {
        printf("加载父提交失败: %s\n", head_hash);
        return -1;
    }

    // 3. 新提交 = 父提交的文件清单 + 暂存区的改动
    static Commit new_commit;
    memset(&new_commit, 0, sizeof(new_commit));

    if (inheritFiles(&new_commit, &parent_commit) != 0) {
        printf("父提交文件清单异常！\n");
        return -1;
    }
    if (applyAddedChanges(&new_commit, &staging) != 0) {
        printf("提交的文件数量超出上限！\n");
        return -1;
    }
    applyRemovedChanges(&new_commit, &staging);

    // 4. 元信息 + 哈希
    strncpy(new_commit.parent_hash, head_hash, HASH_LEN);
    strcpy(new_commit.merge_parent_hash, "00000000");
    strncpy(new_commit.message, message, MAX_MESSAGE_LEN - 1);
    new_commit.timestamp = time(NULL);
    buildCommitHash(&new_commit);

    // 5. 落盘：提交 → 分支指针 → 清空暂存区
    if (saveCommit(&new_commit) != 0) {
        printf("保存提交失败！\n");
        return -1;
    }

    char branch_name[MAX_BRANCH_NAME_LEN];
    if (readHeadBranch(branch_name, sizeof(branch_name)) != 0) {
        printf("读取当前分支失败！\n");
        return -1;
    }
    if (updateBranchHead(branch_name, new_commit.hash) != 0) {
        printf("更新分支指针失败！\n");
        return -1;
    }

    staging.added_count = 0;
    staging.removed_count = 0;
    memset(staging.added_files, 0, sizeof(staging.added_files));
    memset(staging.added_hashes, 0, sizeof(staging.added_hashes));
    memset(staging.removed_files, 0, sizeof(staging.removed_files));

    if (saveStagingArea(&staging) != 0) {
        printf("清空暂存区失败！\n");
        return -1;
    }

    printf("提交成功！提交ID: %s\n", new_commit.hash);
    printf("[%s %s] %s\n", branch_name, new_commit.hash, new_commit.message);
    return 0;
}
