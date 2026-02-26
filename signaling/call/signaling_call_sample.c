/**
 * @file signaling_call_sample.c
 * @brief NIM SDK 独立信令 —— 呼叫方示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 独立信令实现呼叫流程的"呼叫方"角色。
 *   登录成功后，使用 nim_signaling_call 组合接口（创建频道 + 加入 + 邀请对方），
 *   等待对方接受邀请的在线通知，然后向对方发送一条自定义控制指令，
 *   最后关闭频道并退出。
 *
 *   需要配合 signaling_callee_sample 一起运行：
 *     1. 先启动 callee（被叫方），等待其登录成功
 *     2. 再启动 caller（本程序），发起呼叫
 *
 * 涉及接口：
 *   - nim_client_init                       初始化 SDK
 *   - nim_client_login                      登录
 *   - nim_signaling_reg_online_notify_cb    注册信令在线通知回调
 *   - nim_signaling_call                    呼叫（创建频道+加入+邀请）
 *   - nim_signaling_control                 发送自定义控制指令
 *   - nim_signaling_close                   关闭频道
 *   - nim_client_logout                     登出
 *   - nim_client_cleanup                    清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   # 终端 1: ./signaling_callee_sample --env-dir samples/
 *   # 终端 2: ./signaling_call_sample --env-dir samples/
 */

#include <stdbool.h>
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

static const char* g_callee_account = NULL;
static char g_channel_id[256] = {0};
static char g_request_id[64] = "caller_req_001";
static bool g_closing = false;

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_close_channel(void* data);

/* ------------------------------------------------------------------ */
/*  Signaling callbacks                                                */
/* ------------------------------------------------------------------ */

/** 控制指令发送回调 */
static void on_control_cb(int code, void* opt_res_param, const void* user_data) {
    (void)opt_res_param;
    (void)user_data;
    printf("[caller] control send result: code=%d (%s)\n", code, nim_sample_res_code_str(code));
    if (code == kNIMResSuccess) {
        printf("[caller] control message sent successfully!\n");
    } else {
        fprintf(stderr, "[caller] control send failed: code=%d\n", code);
    }
}

/** 发送控制指令（主线程） */
static void do_send_control(void* data) {
    (void)data;
    printf("[caller] sending control message to callee ...\n");

    NIMSignalingControlParam param;
    memset(&param, 0, sizeof(param));
    param.channel_id_ = g_channel_id;
    param.account_id_ = (char*)g_callee_account;
    param.custom_info_ = "hello_from_caller";

    nim_signaling_control(&param, on_control_cb, NULL);
}

/** 关闭频道回调 */
static void on_close_cb(int code, void* opt_res_param, const void* user_data) {
    (void)opt_res_param;
    (void)user_data;
    printf("[caller] close channel result: code=%d (%s)\n", code, nim_sample_res_code_str(code));
    if (code == kNIMResSuccess) {
        printf("[caller] channel closed successfully!\n");
        nim_sample_set_result(0);
    } else {
        fprintf(stderr, "[caller] close channel failed: code=%d\n", code);
    }
    nim_sample_logout_and_exit(NULL);
}

/** 关闭频道（主线程） */
static void do_close_channel(void* data) {
    (void)data;
    if (g_closing)
        return;
    g_closing = true;
    printf("[caller] closing channel: %s\n", g_channel_id);

    nim_signaling_closure_t param;
    memset(&param, 0, sizeof(param));
    param.channel_id_ = g_channel_id;
    param.custom_info_ = "";
    param.offline_enabled_ = true;

    nim_signaling_close(&param, on_close_cb, NULL);
}

/** 在线通知回调（后台线程） —— 接收对方的接受/拒绝/控制等事件 */
typedef struct {
    nim_signaling_notification_type_t event_type;
    char from_account[256];
    char custom_info[1024];
} notify_event_t;

static void handle_notify_event(void* data) {
    notify_event_t* ev = (notify_event_t*)data;

    switch (ev->event_type) {
        case kNIMSignalingEventTypeAccept:
            printf("\n[caller] callee '%s' ACCEPTED the invitation!\n", ev->from_account);
            printf("[caller] custom_info: %s\n", ev->custom_info);
            printf("[caller] sending control message in 3s (waiting for callee to join) ...\n");
            nim_loop_post_delayed(do_send_control, NULL, 3000);
            /* Also schedule close as fallback in case control callback doesn't fire */
            nim_loop_post_delayed(do_close_channel, NULL, 8000);
            break;

        case kNIMSignalingEventTypeReject:
            printf("\n[caller] callee '%s' REJECTED the invitation.\n", ev->from_account);
            printf("[caller] custom_info: %s\n", ev->custom_info);
            nim_sample_logout_and_exit(NULL);
            break;

        case kNIMSignalingEventTypeCtrl:
            printf("\n[caller] received control from '%s': %s\n", ev->from_account, ev->custom_info);
            break;

        case kNIMSignalingEventTypeJoin:
            printf("\n[caller] '%s' joined the channel\n", ev->from_account);
            break;

        case kNIMSignalingEventTypeLeave:
            printf("\n[caller] '%s' left the channel\n", ev->from_account);
            break;

        default:
            printf("\n[caller] received notification: type=%d from=%s\n", ev->event_type, ev->from_account);
            break;
    }

    free(ev);
}

static void on_online_notify(const nim_signaling_notification_info_t* notify_info, const void* user_data) {
    (void)user_data;
    if (!notify_info || !notify_info->notification)
        return;

    const nim_signaling_notification_t* n = notify_info->notification;

    notify_event_t* ev = (notify_event_t*)calloc(1, sizeof(notify_event_t));
    if (!ev)
        return;

    ev->event_type = n->event_type;
    if (n->from_account_id)
        snprintf(ev->from_account, sizeof(ev->from_account), "%s", n->from_account_id);
    if (n->custom_info)
        snprintf(ev->custom_info, sizeof(ev->custom_info), "%s", n->custom_info);

    nim_loop_post(handle_notify_event, ev);
}

/* ------------------------------------------------------------------ */
/*  Call operation                                                      */
/* ------------------------------------------------------------------ */

/** 呼叫回调（后台线程） */
typedef struct {
    int code;
    char channel_id[256];
} call_result_event_t;

static void handle_call_result(void* data) {
    call_result_event_t* ev = (call_result_event_t*)data;

    printf("[caller] call result: code=%d (%s)\n", ev->code, nim_sample_res_code_str(ev->code));

    if (ev->code == kNIMResSuccess || ev->code == 10201 || ev->code == 10202) {
        snprintf(g_channel_id, sizeof(g_channel_id), "%s", ev->channel_id);
        printf("[caller] channel created and joined: %s\n", g_channel_id);
        if (ev->code == 10201 || ev->code == 10202) {
            printf("[caller] note: callee may be offline (code=%d), invite stored offline\n", ev->code);
        }
        printf("[caller] invitation sent to '%s', waiting for response ...\n", g_callee_account);
    } else {
        fprintf(stderr, "[caller] call failed: code=%d (%s)\n", ev->code, nim_sample_res_code_str(ev->code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

static void on_call_cb(int code, void* opt_res_param, const void* user_data) {
    (void)user_data;

    call_result_event_t* ev = (call_result_event_t*)calloc(1, sizeof(call_result_event_t));
    if (!ev)
        return;

    ev->code = code;

    if ((code == kNIMResSuccess || code == 10201 || code == 10202) && opt_res_param) {
        /*
         * nim_signaling_call 内部流程：创建频道 -> 加入 -> 邀请
         * 回调的 opt_res_param 实际是邀请结果 nim_signaling_invite_result_t*
         */
        nim_signaling_invite_result_t* res = (nim_signaling_invite_result_t*)opt_res_param;
        if (res->channel_id) {
            snprintf(ev->channel_id, sizeof(ev->channel_id), "%s", res->channel_id);
        }
    }

    nim_loop_post(handle_call_result, ev);
}

/** 发起呼叫（主线程） */
static void do_call(void* data) {
    (void)data;

    printf("\n[caller] calling '%s' ...\n", g_callee_account);

    nim_signaling_call_param_t param;
    memset(&param, 0, sizeof(param));
    param.channel_type_ = kNIMSignalingTypeCustom;
    param.channel_name_ = "";
    param.channel_ext_ = "caller_sample_channel";
    param.uid_ = 0;
    param.account_id_ = (char*)g_callee_account;
    param.request_id_ = g_request_id;
    param.invite_ext_str_ = "Please join my channel";
    param.offline_enabled_ = true;
    param.push_info_ = NULL;

    nim_signaling_call(&param, on_call_cb, NULL);
}

/* ------------------------------------------------------------------ */
/*  Post-login: register callbacks and initiate call                   */
/* ------------------------------------------------------------------ */

static void do_after_login(void* data) {
    (void)data;

    printf("[caller] registering signaling online notify callback ...\n");
    nim_signaling_reg_online_notify_cb(on_online_notify, NULL);
    printf("[caller] callback registered\n");

    /* 延迟一点再发起呼叫，确保回调注册生效 */
    nim_loop_post_delayed(do_call, NULL, 500);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Signaling Caller Sample — initiates a call to the callee.\n"
        "\n"
        "Options:\n"
        "  --appkey          <APPKEY>   Application key\n"
        "  --account         <ACCOUNT>  Caller account\n"
        "  --token           <TOKEN>    Caller login token\n"
        "  --assist-account  <ACCOUNT>  Callee account (the one being called)\n"
        "  --env-dir         <DIR>      Directory containing .env / .env.local\n"
        "  --help                       Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  # Terminal 1 (callee): ./signaling_callee_sample --env-dir samples/\n"
        "  # Terminal 2 (caller): ./%s --env-dir samples/\n",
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

    /* Parse sample-specific args */
    const char* cli_assist_account = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc) {
            cli_assist_account = argv[++i];
        }
    }

    g_callee_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_callee_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Signaling Call Sample (Caller)\n");
    printf("  appkey:  %s\n", args.appkey);
    printf("  account: %s\n", args.account);
    printf("  token:   %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  callee:  %s\n", g_callee_account);

    if (nim_sample_init(&args, "signaling_call_sample", "sig_call_db_key_000000000000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_after_login, 60000);
}
