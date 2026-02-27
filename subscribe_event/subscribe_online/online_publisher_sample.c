/**
 * @file online_publisher_sample.c
 * @brief NIM SDK 在线状态订阅示例 —— 被订阅方（Account B）
 *
 * 场景描述：
 *   配合 subscribe_online_sample 使用。本程序以 Account B 登录 SDK，
 *   登录动作本身会触发 NIM 服务器自动发布在线状态事件（event_type=1），
 *   订阅方（Account A）即可收到 B 上线的事件推送。
 *   登录成功后等待数秒，然后登出（触发下线事件），再退出。
 *
 *   需要配合 subscribe_online_sample 一起运行：
 *     1. 先启动 subscribe_online_sample（Account A），等待订阅完成
 *     2. 再启动本程序（Account B），触发上线/下线事件
 *
 * 涉及接口：
 *   - nim_client_init        初始化 SDK
 *   - nim_client_login       登录（触发上线事件）
 *   - nim_client_logout      登出（触发下线事件）
 *   - nim_client_cleanup     清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT(=NIM_ASSIST_ACCOUNT), NIM_TOKEN(=NIM_ASSIST_TOKEN)
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   # 终端 1: ./subscribe_online_sample
 *   # 终端 2: ./online_publisher_sample
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_sample_util.h"

/* ------------------------------------------------------------------ */
/*  Post-login: wait then logout                                       */
/* ------------------------------------------------------------------ */

static void do_after_login(void* data) {
    (void)data;

    printf("[publisher] logged in successfully! Online state event has been published automatically.\n");
    printf("[publisher] the subscriber should now receive an online event push.\n");
    printf("[publisher] waiting 10 seconds before logout (to trigger offline event) ...\n");

    nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 10000);
    nim_sample_set_result(0);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Online State Publisher — logs in as Account B to trigger online/offline events.\n"
        "\n"
        "Options:\n"
        "  --appkey   <APPKEY>   Application key\n"
        "  --account  <ACCOUNT>  Publisher account (Account B)\n"
        "  --token    <TOKEN>    Login token\n"
        "  --env-dir  <DIR>      Directory containing .env / .env.local\n"
        "  --help                Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Note: Uses NIM_ASSIST_ACCOUNT / NIM_ASSIST_TOKEN from .env by default,\n"
        "      or override with --account and --token.\n"
        "\n"
        "Quick start:\n"
        "  # Terminal 1 (subscriber): ./subscribe_online_sample\n"
        "  # Terminal 2 (publisher):  ./%s\n",
        prog, prog);
}

/* ------------------------------------------------------------------ */
/*  main                                                               */
/* ------------------------------------------------------------------ */

int main(int argc, char* argv[]) {
    nim_sample_args_t args;
    nim_sample_parse_args(argc, argv, &args);

    if (args.help) {
        print_usage(argv[0]);
        return 0;
    }

    /*
     * 被订阅方优先使用 NIM_ASSIST_ACCOUNT / NIM_ASSIST_TOKEN 作为凭证，
     * 如果用户通过 --account/--token 显式传入 CLI 参数则使用 CLI 参数。
     */
    bool has_cli_account = false;
    bool has_cli_token = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--account") == 0 && i + 1 < argc) {
            has_cli_account = true;
            i++;
        } else if (strcmp(argv[i], "--token") == 0 && i + 1 < argc) {
            has_cli_token = true;
            i++;
        }
    }
    if (!has_cli_account) {
        const char* assist = nim_env_get("NIM_ASSIST_ACCOUNT", NULL);
        if (assist)
            args.account = assist;
    }
    if (!has_cli_token) {
        const char* assist_token = nim_env_get("NIM_ASSIST_TOKEN", NULL);
        if (assist_token)
            args.token = assist_token;
    }

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;

    printf("NIM SDK Online State Publisher (Account B)\n");
    printf("  appkey:  %s\n", args.appkey);
    printf("  account: %s\n", args.account);
    printf("  token:   %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("\n");
    printf("[publisher] logging in to trigger online state event ...\n");

    if (nim_sample_init(&args, "online_publisher_sample", "onl_pub_db_key_000000000000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_after_login, 30000);
}
