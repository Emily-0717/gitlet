#include "gitlet.h"

// ==================== 主程序：命令行解析 ====================

// 按《C-Gitlet 实现步骤》后续阶段补充：
//   gitlet init
//   gitlet add <file>
//   gitlet commit <message>
//   gitlet log
//   gitlet status
// 当前为占位实现，保证工程可以编译链接
int main(int argc, char* argv[]) {
    if (argc < 2) {
        printf("用法: gitlet <command> [args]\n");
        printf("命令分发将在后续阶段实现\n");
        return 1;
    }

    printf("gitlet: 命令「%s」尚未实现\n", argv[1]);
    return 1;
}
