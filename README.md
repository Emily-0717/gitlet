# Gitlet（C 语言实现）

数据结构课程设计作业一：用 C 语言实现一个简化版 Git —— **Gitlet**，支持版本快照、分支、提交历史与工作区状态管理。

## 作业要求

- 课程文档：《26-27-1 数据结构课程设计大作业》作业一
- 设计文档：《C-Gitlet 设计文档》
- 实现步骤：《C-Gitlet 实现步骤》
- **基础要求**：实现 `init`、`add`、`commit`、`log`、`status` 五个命令
- 基础之上可选：`rm`、`global-log`、`find`、`checkout`、`branch`、`rm-branch`、`reset`、`merge`（加分项）

## 设计要点

Gitlet 的本质是「内容寻址的文件快照库」：

| 概念 | 实现方式 |
|---|---|
| 文件内容 | 存到 `.gitlet/objects/`，文件名用内容的 SHA-1 哈希 |
| 提交（commit） | 链表串起来的历史，每个提交记录 message、时间戳、父提交、文件映射表 |
| 分支（branch） | 一条字符串到提交哈希的映射，`.gitlet/refs/heads/` 下的文件即分支指针 |
| 暂存区（stage） | `.gitlet/staging/` 记录 `add` 过但还没 `commit` 的文件 |
| HEAD | `.gitlet/HEAD` 指向当前分支 |

数据结构选型：提交历史用**链表**（单向回溯父提交）、某次提交的文件清单用**哈希表 / 有序数组**（按路径查找）、目录遍历用**递归 + 动态数组**、分支管理与 BFS 找公共祖先时用**队列**。

## 计划文件结构

```
gitlet/
├── gitlet.h        # 接口：常量、数据结构、函数声明
├── gitlet.c        # 实现：工具函数、核心功能、内部辅助函数
├── gitlet_main.c   # main 函数与命令行参数解析
└── README.md
```

## 编译与运行

```bash
gcc -Wall -Wextra -std=c11 -o gitlet gitlet_main.c gitlet.c -lcrypto
./gitlet init
./gitlet add a.txt
./gitlet commit "first commit"
./gitlet log
./gitlet status
```

Windows（MinGW）下若没有 OpenSSL，可先用自带实现替换 SHA-1，编译命令去掉 `-lcrypto`。

## 开发计划

按《C-Gitlet 实现步骤》分阶段推进，每阶段单独提交：

1. 项目骨架：`gitlet.h` 常量与数据结构、命令行分发
2. `init`：创建 `.gitlet` 目录树与 HEAD
3. `add`：暂存区与文件哈希
4. `commit`：提交对象、分支指针、历史链表
5. `log`：遍历提交链输出历史
6. `status`：对比工作区、暂存区与当前提交
7. 扩展命令与测试
