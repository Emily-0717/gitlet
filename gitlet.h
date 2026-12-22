#ifndef GITLET_H
#define GITLET_H

// ==================== 系统头文件 ====================
#include <stdio.h>      // 用于输入输出（printf, fopen, fread等）
#include <stdlib.h>     // 用于动态内存分配（malloc, free）
#include <string.h>     // 用于字符串操作（strcpy, strcmp, strncpy等）
#include <stdbool.h>    // 用于布尔类型（bool, true, false）
#include <time.h>       // 用于时间戳（time_t, time）
#include <sys/stat.h>   // 用于文件状态（stat, S_ISREG）
#include <dirent.h>     // 用于目录操作（opendir, readdir）

// ==================== 常量定义 ====================

#define MAX_PATH_LEN 256
#define MAX_MESSAGE_LEN 512
#define MAX_BRANCH_NAME_LEN 64
#define MAX_REMOTE_NAME_LEN 64
#define HASH_LEN 40  // SHA-1哈希长度（简化版使用前8位）
#define MAX_FILES 1000
#define MAX_BRANCHES 100
#define MAX_REMOTES 10

// Gitlet目录结构
#define GITLET_DIR ".gitlet"
#define COMMITS_DIR ".gitlet/commits"
#define BLOBS_DIR ".gitlet/blobs"
#define BRANCHES_DIR ".gitlet/branches"
#define STAGING_DIR ".gitlet/staging"
#define REMOTES_DIR ".gitlet/remotes"
#define HEAD_FILE ".gitlet/HEAD"
#define BRANCHES_FILE ".gitlet/branches.txt"
#define REMOTES_FILE ".gitlet/remotes.txt"

// ==================== 数据结构定义 ====================

// 文件Blob（存储文件内容）
typedef struct Blob {
    char hash[HASH_LEN + 1];      // 文件内容的哈希值
    char content[8192];            // 文件内容（简化版，实际应该动态分配）
    size_t size;                  // 文件大小
} Blob;

// 提交节点（Commit）
typedef struct Commit {
    char hash[HASH_LEN + 1];      // 提交的哈希值
    char parent_hash[HASH_LEN + 1]; // 父提交的哈希值
    char merge_parent_hash[HASH_LEN + 1]; // 合并时的第二个父提交
    char message[MAX_MESSAGE_LEN]; // 提交消息
    time_t timestamp;              // 提交时间戳
    char files[MAX_FILES][MAX_PATH_LEN]; // 本次提交包含的文件路径
    char file_hashes[MAX_FILES][HASH_LEN + 1]; // 对应文件的哈希值
    int file_count;                // 文件数量
} Commit;

// 分支
typedef struct Branch {
    char name[MAX_BRANCH_NAME_LEN]; // 分支名称
    char head_commit[HASH_LEN + 1];  // 分支指向的提交哈希
} Branch;

// 暂存区
typedef struct StagingArea {
    char added_files[MAX_FILES][MAX_PATH_LEN];    // 添加的文件
    char added_hashes[MAX_FILES][HASH_LEN + 1];   // 对应文件的哈希
    char removed_files[MAX_FILES][MAX_PATH_LEN];   // 移除的文件
    int added_count;                               // 添加的文件数量
    int removed_count;                             // 移除的文件数量
} StagingArea;

// 远程仓库
typedef struct Remote {
    char name[MAX_REMOTE_NAME_LEN];  // 远程名称
    char path[MAX_PATH_LEN];         // 远程路径
} Remote;

// 仓库（Repository）
typedef struct Repository {
    char current_branch[MAX_BRANCH_NAME_LEN];    // 当前分支名称
    StagingArea staging;                          // 暂存区
    bool initialized;                             // 是否已初始化
} Repository;

// ==================== 工具函数接口 ====================

/**
 * 计算字符串的哈希值（简化版SHA-1，实际使用前8位）
 * @param str 输入字符串
 * @param output 输出的哈希字符串（至少HASH_LEN+1字节）
 */
void computeHash(const char* str, char* output);

/**
 * 读取文件内容
 * @param filepath 文件路径
 * @param content 输出缓冲区
 * @param max_size 缓冲区最大大小
 * @return 实际读取的字节数，失败返回-1
 */
int readFileContent(const char* filepath, char* content, size_t max_size);

/**
 * 写入文件内容
 * @param filepath 文件路径
 * @param content 文件内容
 * @param size 内容大小
 * @return 成功返回0，失败返回-1
 */
int writeFileContent(const char* filepath, const char* content, size_t size);

/**
 * 检查文件是否存在
 * @param filepath 文件路径
 * @return 存在返回true，否则返回false
 */
bool fileExists(const char* filepath);

/**
 * 复制文件
 * @param src 源文件路径
 * @param dst 目标文件路径
 * @return 成功返回0，失败返回-1
 */
int copyFile(const char* src, const char* dst);

/**
 * 删除文件
 * @param filepath 文件路径
 * @return 成功返回0，失败返回-1
 */
int deleteFile(const char* filepath);

/**
 * 创建目录（如果不存在）
 * @param dirpath 目录路径
 * @return 成功返回0，失败返回-1
 */
int createDirectory(const char* dirpath);

/**
 * 获取当前工作目录的所有文件（排除.gitlet）
 * @param files 输出文件路径数组
 * @param max_count 最大文件数量
 * @return 实际文件数量
 */
int getWorkingFiles(char files[][MAX_PATH_LEN], int max_count);

/**
 * 复制目录及其内容
 * @param src 源目录路径
 * @param dst 目标目录路径
 * @return 成功返回0，失败返回-1
 */
int copyDirectory(const char* src, const char* dst);

/**
 * 规范化路径分隔符（将/转换为系统分隔符）
 * @param path 路径字符串
 */
void normalizePath(char* path);

// ==================== 核心功能接口 ====================

/**
 * 初始化Gitlet仓库
 * @return 成功返回0，失败返回-1
 */
int gitletInit(void);

/**
 * 添加文件到暂存区
 * @param filepath 文件路径
 * @return 成功返回0，失败返回-1
 */
int gitletAdd(const char* filepath);

/**
 * 从暂存区移除文件
 * @param filepath 文件路径
 * @return 成功返回0，失败返回-1
 */
int gitletRm(const char* filepath);

/**
 * 提交更改
 * @param message 提交消息
 * @return 成功返回0，失败返回-1
 */
int gitletCommit(const char* message);

/**
 * 显示提交日志
 * @return 成功返回0，失败返回-1
 */
int gitletLog(void);

/**
 * 显示全局日志（所有提交）
 * @return 成功返回0，失败返回-1
 */
int gitletGlobalLog(void);

/**
 * 查找包含指定消息的提交
 * @param message 提交消息
 * @return 成功返回0，失败返回-1
 */
int gitletFind(const char* message);

/**
 * 显示仓库状态
 * @return 成功返回0，失败返回-1
 */
int gitletStatus(void);

/**
 * 检出文件或提交
 * @param arg 文件路径或提交ID或分支名
 * @return 成功返回0，失败返回-1
 */
int gitletCheckout(const char* arg);

/**
 * 检出指定提交的指定文件
 * @param commit_id 提交ID
 * @param filepath 文件路径
 * @return 成功返回0，失败返回-1
 */
int gitletCheckoutFile(const char* commit_id, const char* filepath);

/**
 * 创建新分支
 * @param branch_name 分支名称
 * @return 成功返回0，失败返回-1
 */
int gitletBranch(const char* branch_name);

/**
 * 删除分支
 * @param branch_name 分支名称
 * @return 成功返回0，失败返回-1
 */
int gitletRmBranch(const char* branch_name);

/**
 * 重置到指定提交
 * @param commit_id 提交ID
 * @return 成功返回0，失败返回-1
 */
int gitletReset(const char* commit_id);

/**
 * 合并指定分支到当前分支
 * @param branch_name 要合并的分支名称
 * @return 成功返回0，失败返回-1
 */
int gitletMerge(const char* branch_name);

// ==================== 远程功能接口 ====================

/**
 * 添加远程仓库
 * @param remote_name 远程名称
 * @param remote_path 远程路径（.gitlet目录的路径）
 * @return 成功返回0，失败返回-1
 */
int gitletAddRemote(const char* remote_name, const char* remote_path);

/**
 * 删除远程仓库
 * @param remote_name 远程名称
 * @return 成功返回0，失败返回-1
 */
int gitletRmRemote(const char* remote_name);

/**
 * 推送当前分支到远程
 * @param remote_name 远程名称
 * @param remote_branch_name 远程分支名称
 * @return 成功返回0，失败返回-1
 */
int gitletPush(const char* remote_name, const char* remote_branch_name);

/**
 * 从远程获取分支
 * @param remote_name 远程名称
 * @param remote_branch_name 远程分支名称
 * @return 成功返回0，失败返回-1
 */
int gitletFetch(const char* remote_name, const char* remote_branch_name);

/**
 * 从远程获取并合并分支
 * @param remote_name 远程名称
 * @param remote_branch_name 远程分支名称
 * @return 成功返回0，失败返回-1
 */
int gitletPull(const char* remote_name, const char* remote_branch_name);

// ==================== 内部辅助函数接口 ====================

/**
 * 加载仓库信息
 * @param repo 仓库结构指针
 * @return 成功返回0，失败返回-1
 */
int loadRepository(Repository* repo);

/**
 * 保存仓库信息
 * @param repo 仓库结构指针
 * @return 成功返回0，失败返回-1
 */
int saveRepository(const Repository* repo);

/**
 * 获取当前分支的HEAD提交
 * @param commit 输出提交结构
 * @return 成功返回0，失败返回-1
 */
int getHeadCommit(Commit* commit);

/**
 * 获取当前分支的HEAD提交哈希
 * @param hash 输出哈希字符串
 * @return 成功返回0，失败返回-1
 */
int getHeadCommitHash(char* hash);

/**
 * 更新分支的HEAD
 * @param branch_name 分支名称
 * @param commit_hash 提交哈希
 * @return 成功返回0，失败返回-1
 */
int updateBranchHead(const char* branch_name, const char* commit_hash);

/**
 * 加载分支
 * @param branch_name 分支名称
 * @param branch 输出分支结构
 * @return 成功返回0，失败返回-1
 */
int loadBranch(const char* branch_name, Branch* branch);

/**
 * 保存分支
 * @param branch 分支结构指针
 * @return 成功返回0，失败返回-1
 */
int saveBranch(const Branch* branch);

/**
 * 加载暂存区
 * @param staging 输出暂存区结构
 * @return 成功返回0，失败返回-1
 */
int loadStagingArea(StagingArea* staging);

/**
 * 保存暂存区
 * @param staging 暂存区结构指针
 * @return 成功返回0，失败返回-1
 */
int saveStagingArea(const StagingArea* staging);

/**
 * 查找提交的最近公共祖先
 * @param commit1_hash 提交1的哈希
 * @param commit2_hash 提交2的哈希
 * @param ancestor_hash 输出公共祖先的哈希
 * @return 成功返回0，失败返回-1
 */
int findCommonAncestor(const char* commit1_hash, const char* commit2_hash,
                       char* ancestor_hash);

/**
 * 检查是否有未提交的更改
 * @return 有更改返回true，否则返回false
 */
bool hasUncommittedChanges(void);

/**
 * 检查提交是否在历史中
 * @param ancestor_hash 祖先提交哈希
 * @param commit_hash 提交哈希
 * @return 在历史中返回true，否则返回false
 */
bool isAncestor(const char* ancestor_hash, const char* commit_hash);

/**
 * 获取远程路径
 * @param remote_name 远程名称
 * @param remote_path 输出远程路径
 * @return 成功返回0，失败返回-1
 */
int getRemotePath(const char* remote_name, char* remote_path);

/**
 * 加载远程列表
 * @param remotes 输出远程数组
 * @return 远程数量
 */
int loadRemotes(Remote* remotes);

/**
 * 保存远程列表
 * @param remotes 远程数组
 * @param count 远程数量
 * @return 成功返回0，失败返回-1
 */
int saveRemotes(const Remote* remotes, int count);

/**
 * 加载远程
 * @param remote_name 远程名称
 * @param remote 输出远程结构
 * @return 成功返回0，失败返回-1
 */
int loadRemote(const char* remote_name, Remote* remote);

/**
 * 复制提交及其所有祖先到目标仓库
 * @param commit_hash 提交哈希
 * @param target_gitlet_dir 目标.gitlet目录
 * @return 成功返回0，失败返回-1
 */
int copyCommitAndAncestors(const char* commit_hash, const char* target_gitlet_dir);

/**
 * 复制blob到目标仓库
 * @param blob_hash blob哈希
 * @param target_gitlet_dir 目标.gitlet目录
 * @return 成功返回0，失败返回-1
 */
int copyBlob(const char* blob_hash, const char* target_gitlet_dir);

#endif // GITLET_H
