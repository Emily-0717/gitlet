#include "gitlet.h"

// ==================== 主程序：命令行解析 ====================
// 职责边界：
//   main               只负责「读参数 → 分发 → 返回退出码」
//   printUsage         只负责打印用法
//   dispatchCommand    只负责把命令名映射到具体功能函数
// 具体命令的内部逻辑一律不写在 main 里

// 打印用法说明
static void printUsage(void) {
    printf("用法: gitlet <command> [args]\n");
    printf("\n");
    printf("命令:\n");
    printf("  init                初始化仓库\n");
    printf("  add <file>          添加文件到暂存区\n");
    printf("  commit <message>    提交更改\n");
    printf("  log                 显示提交日志\n");
    printf("  status              显示仓库状态\n");
}

// 命令分发：返回 0 表示执行成功，非 0 表示失败
// 只做「命令名 → 功能函数」的映射，各命令的参数细节在后续阶段补齐
static int dispatchCommand(int argc, char* argv[]) {
    const char* command = argv[1];

    // 只做参数个数校验，不掺业务逻辑
    if (strcmp(command, "add") == 0 || strcmp(command, "commit") == 0) {
        if (argc < 3) {
            printf("错误: %s 需要一个参数\n", command);
            return 1;
        }
    }

    if (strcmp(command, "init") == 0) {
        return gitletInit() == 0 ? 0 : 1;
    }

    if (strcmp(command, "add") == 0) {
        return gitletAdd(argv[2]) == 0 ? 0 : 1;
    }

    if (strcmp(command, "commit") == 0) {
        return gitletCommit(argv[2]) == 0 ? 0 : 1;
    }

    printf("gitlet: 命令「%s」尚未实现\n", command);
    return 1;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage();
        return 1;
    }

    return dispatchCommand(argc, argv);
}
