/**
 * @file signaling_callee_sample.c
 * @brief NIM SDK 独立信令 —— 被叫方示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 独立信令实现呼叫流程的"被叫方"角色。
 *   登录成功后，注册信令在线通知回调，等待呼叫方的邀请。
 *   收到邀请后自动接受，加入频道，等待控制指令，
 *   收到控制指令后回复一条控制消息，然后等待频道关闭通知并退出。
 *
 *   需要配合 signaling_call_sample 一起运行：
 *     1. 先启动 callee（本程序），等待其登录成功
 *     2. 再启动 caller（呼叫方），发起呼叫
 *
 * 涉及接口：
 *   - nim_client_init                       初始化 SDK
 *   - nim_client_login                      登录
 *   - nim_signaling_reg_online_notify_cb    注册信令在线通知回调
 *   - nim_signaling_accept                  接受邀请
 *   - nim_signaling_join                    加入频道
 *   - nim_signaling_control                 发送自定义控制指令
 *   - nim_client_logout                     登出
 *   - nim_client_cleanup                    清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT(=NIM_ASSIST_ACCOUNT), NIM_TOKEN(=NIM_ASSIST_TOKEN)
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   # 终端 1: ./signaling_callee_sample --account ASSIST_ACCOUNT --token ASSIST_TOKEN --env-dir samples/
 *   # 终端 2: ./signaling_call_sample --env-dir samples/
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"
#include "nim_signaling.h"
#include "nim_signaling_def.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static char g_channel_id[256] = {0};
static char g_caller_account[256] = {0};
static char g_request_id[256] = {0};

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_accept_invite(void* data);
static void do_reply_control(void* data);
static void do_join_channel(void* data);

/* ------------------------------------------------------------------ */
/*  Signaling callbacks                                                */
/* ------------------------------------------------------------------ */

/** 控制指令发送回调 */
static void on_control_cb(int code, void* opt_res_param, const void* user_data) {
    (void)opt_res_param;
    (void)user_data;
    printf("[callee] control reply result: code=%d (%s)\n", code, nim_sample_res_code_str(code));
    if (code == kNIMResSuccess) {
        printf("[callee] control reply sent. Waiting for channel close ...\n");
    }
}

/** 回复控制指令（主线程） */
static void do_reply_control(void* data) {
    (void)data;
    printf("[callee] replying with control message ...\n");

    NIMSignalingControlParam param;
    memset(&param, 0, sizeof(param));
    param.channel_id_ = g_channel_id;
    param.account_id_ = g_caller_account;
    param.custom_info_ = "hello_from_callee";

    nim_signaling_control(&param, on_control_cb, NULL);
}

/** 接受邀请回调（后台线程） */
typedef struct {
    int code;
} accept_result_event_t;

static void handle_accept_result(void* data) {
    accept_result_event_t* ev = (accept_result_event_t*)data;

    printf("[callee] accept result: code=%d (%s)\n", ev->code, nim_sample_res_code_str(ev->code));

    if (ev->code == kNIMResSuccess) {
        printf("[callee] invitation accepted! Now joining channel ...\n");
        nim_loop_post_delayed(do_join_channel, NULL, 500);
    } else {
        fprintf(stderr, "[callee] accept failed: code=%d\n", ev->code);
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

static void on_accept_cb(int code, void* opt_res_param, const void* user_data) {
    (void)opt_res_param;
    (void)user_data;

    accept_result_event_t* ev = (accept_result_event_t*)calloc(1, sizeof(accept_result_event_t));
    if (!ev)
        return;

    ev->code = code;
    nim_loop_post(handle_accept_result, ev);
}

/** 接受邀请（主线程） */
static void do_accept_invite(void* data) {
    (void)data;
    printf("[callee] accepting invitation from '%s' ...\n", g_caller_account);

    nim_signaling_acceptance_t param;
    memset(&param, 0, sizeof(param));
    param.channel_id_ = g_channel_id;
    param.account_id_ = g_caller_account;
    param.request_id_ = g_request_id;
    param.accept_custom_info_ = "callee_accepted";
    param.offline_enabled_ = true;

    nim_signaling_accept(&param, on_accept_cb, NULL);
}

/** 加入频道回调（后台线程） */
typedef struct {
    int code;
    int member_count;
} join_result_event_t;

static void handle_join_result(void* data) {
    join_result_event_t* ev = (join_result_event_t*)data;

    printf("[callee] join result: code=%d (%s), members=%d\n", ev->code, nim_sample_res_code_str(ev->code),
        ev->member_count);

    if (ev->code == kNIMResSuccess) {
        printf("[callee] joined channel successfully! Waiting for control messages ...\n");
    } else {
        fprintf(stderr, "[callee] join channel failed: code=%d\n", ev->code);
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

static void on_join_cb(int code, void* opt_res_param, const void* user_data) {
    (void)user_data;

    join_result_event_t* ev = (join_result_event_t*)calloc(1, sizeof(join_result_event_t));
    if (!ev)
        return;

    ev->code = code;
    if (code == kNIMResSuccess && opt_res_param) {
        nim_signaling_join_result_t* res = (nim_signaling_join_result_t*)opt_res_param;
        if (res->info_)
            ev->member_count = res->info_->member_size_;
    }

    nim_loop_post(handle_join_result, ev);
}

/** 加入频道（主线程） */
static void do_join_channel(void* data) {
    (void)data;
    printf("[callee] joining channel: %s\n", g_channel_id);

    nim_signaling_join_param_t param;
    memset(&param, 0, sizeof(param));
    param.channel_id_ = g_channel_id;
    param.custom_info_ = "callee_joined";
    param.uid_ = 0;
    param.offline_enabled_ = true;

    nim_signaling_join(&param, on_join_cb, NULL);
}

/** 在线通知回调（后台线程） */
typedef struct {
    nim_signaling_notification_type_t event_type;
    char from_account[256];
    char custom_info[1024];
    char channel_id[256];
    char to_account[256];
    char request_id[256];
} callee_notify_event_t;

static void handle_notify_event(void* data) {
    callee_notify_event_t* ev = (callee_notify_event_t*)data;

    switch (ev->event_type) {
        case kNIMSignalingEventTypeInvite:
            printf("\n[callee] received INVITE from '%s'!\n", ev->from_account);
            printf("[callee] channel_id: %s\n", ev->channel_id);
            printf("[callee] custom_info: %s\n", ev->custom_info);

            /* 保存频道信息 */
            snprintf(g_channel_id, sizeof(g_channel_id), "%s", ev->channel_id);
            snprintf(g_caller_account, sizeof(g_caller_account), "%s", ev->from_account);
            snprintf(g_request_id, sizeof(g_request_id), "%s", ev->request_id);

            /* 先接受邀请，再加入频道 */
            printf("[callee] will accept invite in 1s ...\n");
            nim_loop_post_delayed(do_accept_invite, NULL, 1000);
            break;

        case kNIMSignalingEventTypeCtrl:
            printf("\n[callee] received CONTROL from '%s': %s\n", ev->from_account, ev->custom_info);
            printf("[callee] replying with control message in 1s ...\n");
            nim_loop_post_delayed(do_reply_control, NULL, 1000);
            break;

        case kNIMSignalingEventTypeClose:
            printf("\n[callee] channel CLOSED by '%s'\n", ev->from_account);
            printf("[callee] signaling flow complete!\n");
            nim_sample_set_result(0);
            nim_sample_logout_and_exit(NULL);
            break;

        case kNIMSignalingEventTypeJoin:
            printf("\n[callee] '%s' joined the channel\n", ev->from_account);
            break;

        case kNIMSignalingEventTypeLeave:
            printf("\n[callee] '%s' left the channel\n", ev->from_account);
            break;

        default:
            printf("\n[callee] received notification: type=%d from=%s\n", ev->event_type, ev->from_account);
            break;
    }

    free(ev);
}

static void on_online_notify(const nim_signaling_notification_info_t* notify_info, const void* user_data) {
    (void)user_data;
    if (!notify_info || !notify_info->notification)
        return;

    const nim_signaling_notification_t* n = notify_info->notification;

    callee_notify_event_t* ev = (callee_notify_event_t*)calloc(1, sizeof(callee_notify_event_t));
    if (!ev)
        return;

    ev->event_type = n->event_type;
    if (n->from_account_id)
        snprintf(ev->from_account, sizeof(ev->from_account), "%s", n->from_account_id);
    if (n->custom_info)
        snprintf(ev->custom_info, sizeof(ev->custom_info), "%s", n->custom_info);
    if (n->channel && n->channel->channel_id_)
        snprintf(ev->channel_id, sizeof(ev->channel_id), "%s", n->channel->channel_id_);

    /* 对于邀请事件，提取 request_id 和 to_account */
    if (n->event_type == kNIMSignalingEventTypeInvite) {
        const nim_signaling_notification_invite_t* invite = (const nim_signaling_notification_invite_t*)notify_info;
        if (invite->request_id_)
            snprintf(ev->request_id, sizeof(ev->request_id), "%s", invite->request_id_);
        if (invite->to_account_id_)
            snprintf(ev->to_account, sizeof(ev->to_account), "%s", invite->to_account_id_);
    }

    nim_loop_post(handle_notify_event, ev);
}

/* ------------------------------------------------------------------ */
/*  Post-login: register callbacks and wait                            */
/* ------------------------------------------------------------------ */

static void do_after_login(void* data) {
    (void)data;

    printf("[callee] registering signaling online notify callback ...\n");
    nim_signaling_reg_online_notify_cb(on_online_notify, NULL);
    printf("[callee] callback registered\n");
    printf("[callee] waiting for incoming call ... (timeout 60s)\n");
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Signaling Callee Sample — waits for a call, accepts, and exchanges control messages.\n"
        "\n"
        "Options:\n"
        "  --appkey   <APPKEY>   Application key\n"
        "  --account  <ACCOUNT>  Callee account (the one being called)\n"
        "  --token    <TOKEN>    Callee login token\n"
        "  --env-dir  <DIR>      Directory containing .env / .env.local\n"
        "  --help                Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Note: The callee uses NIM_ASSIST_ACCOUNT / NIM_ASSIST_TOKEN from .env by default,\n"
        "      or you can override with --account and --token.\n"
        "\n"
        "Quick start:\n"
        "  # Terminal 1 (callee): ./%s --account ASSIST_ACCOUNT --token ASSIST_TOKEN --env-dir samples/\n"
        "  # Terminal 2 (caller): ./signaling_call_sample --env-dir samples/\n",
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
     * 被叫方优先使用 NIM_ASSIST_ACCOUNT / NIM_ASSIST_TOKEN 作为凭证，
     * 如果用户通过 --account/--token 显式传入 CLI 参数则使用 CLI 参数。
     * 注意：nim_sample_parse_args 已从 NIM_ACCOUNT 读取了 args.account，
     * 但被叫方应使用 NIM_ASSIST_ACCOUNT，所以需要检查是否有 CLI 显式传入。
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

    printf("NIM SDK Signaling Callee Sample (Callee)\n");
    printf("  appkey:  %s\n", args.appkey);
    printf("  account: %s\n", args.account);
    printf("  token:   %s***\n", (strlen(args.token) > 4) ? "****" : "");

    if (nim_sample_init(&args, "signaling_callee_sample", "sig_clee_db_key_000000000000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_after_login, 60000);
}
