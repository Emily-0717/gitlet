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

#endif // GITLET_H
