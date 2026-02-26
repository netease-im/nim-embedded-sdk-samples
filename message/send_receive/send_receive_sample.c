/**
 * @file send_receive_message_sample.c
 * @brief NIM SDK 收发消息示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 实现 P2P 文本消息的收发。
 *   登录成功后，注册消息接收回调，发送一条文本消息给指定用户，
 *   等待发送回执和可能的回复消息，然后登出并清理 SDK。
 *
 * 涉及接口：
 *   - nim_client_init        初始化 SDK
 *   - nim_client_login       登录
 *   - nim_talk_reg_ack_cb    注册发送消息回执回调
 *   - nim_talk_reg_receive_cb 注册接收消息回调
 *   - nim_talk_send_msg      发送消息
 *   - nim_tool_get_uuid      生成消息客户端 ID
 *   - nim_global_free_buf    释放 SDK 内部分配的内存
 *   - nim_client_logout      登出
 *   - nim_client_cleanup     清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account, --message
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./send_receive_message_sample --assist-account TARGET_ACCOUNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_global.h"
#include "nim_msglog_def.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"
#include "nim_session_def.h"
#include "nim_talk.h"
#include "nim_talk_def.h"
#include "nim_tools.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_to_account = NULL;
static const char* g_message_text = NULL;

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static const char* msg_type_str(int type) {
    switch (type) {
        case kNIMMessageTypeText:
            return "text";
        case kNIMMessageTypeImage:
            return "image";
        case kNIMMessageTypeAudio:
            return "audio";
        case kNIMMessageTypeVideo:
            return "video";
        case kNIMMessageTypeLocation:
            return "location";
        case kNIMMessageTypeNotification:
            return "notification";
        case kNIMMessageTypeFile:
            return "file";
        case kNIMMessageTypeTips:
            return "tips";
        case kNIMMessageTypeRobot:
            return "robot";
        case kNIMMessageTypeCustom:
            return "custom";
        default:
            return "unknown";
    }
}

/**
 * 构造文本消息 JSON
 *
 * 消息结构示例：
 * {
 *   "to_type": 0,           // P2P
 *   "to_accid": "user123",  // 接收方
 *   "msg_type": 0,          // 文本消息
 *   "msg_body": "Hello!",   // 消息内容
 *   "client_msg_id": "uuid" // 客户端消息ID
 * }
 */
static char* build_text_message(const char* to_account, const char* text) {
    /* 使用 SDK 工具生成 UUID 作为客户端消息 ID */
    const char* uuid_raw = nim_tool_get_uuid();
    if (!uuid_raw)
        return NULL;

    /* 复制 UUID，因为后面需要释放 SDK 内存 */
    char uuid[128];
    snprintf(uuid, sizeof(uuid), "%s", uuid_raw);
    nim_global_free_buf((void*)uuid_raw);

    cJSON* msg = cJSON_CreateObject();
    if (!msg)
        return NULL;

    cJSON_AddNumberToObject(msg, kNIMMsgKeyToType, kNIMSessionTypeP2P);
    cJSON_AddStringToObject(msg, kNIMMsgKeyToAccount, to_account);
    cJSON_AddNumberToObject(msg, kNIMMsgKeyType, kNIMMessageTypeText);
    cJSON_AddStringToObject(msg, kNIMMsgKeyBody, text);
    cJSON_AddStringToObject(msg, kNIMMsgKeyClientMsgid, uuid);

    char* json_str = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);
    return json_str;
}

/* ------------------------------------------------------------------ */
/*  Message receive callback                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    char from_account[256];
    char body[4096];
    int msg_type;
    long long time;
} receive_msg_event_t;

/**
 * 主线程处理收到的消息
 */
static void handle_receive_msg(void* data) {
    receive_msg_event_t* ev = (receive_msg_event_t*)data;
    printf("\n[recv] message received!\n");
    printf("  from:    %s\n", ev->from_account);
    printf("  type:    %s (%d)\n", msg_type_str(ev->msg_type), ev->msg_type);
    printf("  body:    %s\n", ev->body);
    printf("  time:    %lld\n", ev->time);
    free(ev);
}

/**
 * SDK 接收消息回调（后台线程）
 *
 * 回调 JSON 结构：
 * {
 *   "rescode": 200,
 *   "feature": 0,
 *   "content": { ... 消息结构 ... }
 * }
 */
static void on_receive_msg_callback(const char* content, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    cJSON* root = cJSON_Parse(content);
    if (!root)
        return;

    /* 获取消息内容 —— 在 "content" 字段中 */
    cJSON* msg_content = cJSON_GetObjectItemCaseSensitive(root, kNIMMsgKeyLocalReceiveMsgContent);
    cJSON* msg = msg_content ? cJSON_Parse(msg_content->valuestring) : NULL;
    if (!msg) {
        /* 如果没有 content 包裹，可能直接就是消息体 */
        msg = root;
        root = NULL;
    }

    receive_msg_event_t* ev = (receive_msg_event_t*)calloc(1, sizeof(receive_msg_event_t));
    if (!ev) {
        if (root)
            cJSON_Delete(root);
        if (msg != root)
            cJSON_Delete(msg);
        return;
    }

    cJSON* item = cJSON_GetObjectItemCaseSensitive(msg, kNIMMsgKeyFromAccount);
    if (cJSON_IsString(item) && item->valuestring)
        snprintf(ev->from_account, sizeof(ev->from_account), "%s", item->valuestring);

    item = cJSON_GetObjectItemCaseSensitive(msg, kNIMMsgKeyType);
    if (cJSON_IsNumber(item))
        ev->msg_type = item->valueint;

    item = cJSON_GetObjectItemCaseSensitive(msg, kNIMMsgKeyBody);
    if (cJSON_IsString(item) && item->valuestring)
        snprintf(ev->body, sizeof(ev->body), "%s", item->valuestring);

    item = cJSON_GetObjectItemCaseSensitive(msg, kNIMMsgKeyTime);
    if (cJSON_IsNumber(item))
        ev->time = (long long)item->valuedouble;

    if (root)
        cJSON_Delete(root);
    if (msg != root)
        cJSON_Delete(msg);

    nim_loop_post(handle_receive_msg, ev);
}

/* ------------------------------------------------------------------ */
/*  Message send ack callback                                          */
/* ------------------------------------------------------------------ */

typedef struct {
    char msg_id[128];
    char talk_id[128];
    int rescode;
} send_ack_event_t;

/**
 * 主线程处理发送回执
 */
static void handle_send_ack(void* data) {
    send_ack_event_t* ev = (send_ack_event_t*)data;

    printf("\n[send-ack] send result: code=%d (%s)\n", ev->rescode, nim_sample_res_code_str(ev->rescode));
    printf("  msg_id:  %s\n", ev->msg_id);
    printf("  talk_id: %s\n", ev->talk_id);

    if (ev->rescode == kNIMResSuccess) {
        printf("\n[send] message sent successfully! Waiting 5s for incoming messages ...\n");
        nim_sample_set_result(0);
        nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 5000);
    } else {
        fprintf(
            stderr, "\n[send] message send failed: code=%d (%s)\n", ev->rescode, nim_sample_res_code_str(ev->rescode));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 发送消息回执回调（后台线程）
 *
 * 回调 JSON 结构：
 * {
 *   "msg_id": "...",
 *   "talk_id": "...",
 *   "rescode": 200,
 *   "msg_timetag": 1234567890
 * }
 */
static void on_send_ack_callback(const char* result, const void* user_data) {
    (void)user_data;

    cJSON* root = cJSON_Parse(result);
    if (!root)
        return;

    send_ack_event_t* ev = (send_ack_event_t*)calloc(1, sizeof(send_ack_event_t));
    if (!ev) {
        cJSON_Delete(root);
        return;
    }

    cJSON* item = cJSON_GetObjectItemCaseSensitive(root, kNIMSendAckKeyMsgId);
    if (cJSON_IsString(item) && item->valuestring)
        snprintf(ev->msg_id, sizeof(ev->msg_id), "%s", item->valuestring);

    item = cJSON_GetObjectItemCaseSensitive(root, kNIMSendAckKeyTalkId);
    if (cJSON_IsString(item) && item->valuestring)
        snprintf(ev->talk_id, sizeof(ev->talk_id), "%s", item->valuestring);

    item = cJSON_GetObjectItemCaseSensitive(root, kNIMSendAckKeyRescode);
    if (cJSON_IsNumber(item))
        ev->rescode = item->valueint;

    cJSON_Delete(root);

    nim_loop_post(handle_send_ack, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_send_message(void* data) {
    (void)data;

    printf("\n[send] sending text message to '%s': \"%s\"\n", g_to_account, g_message_text);

    char* msg_json = build_text_message(g_to_account, g_message_text);
    if (!msg_json) {
        fprintf(stderr, "[send] failed to build message JSON\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    nim_talk_send_msg(msg_json, "", NULL, NULL);
    free(msg_json);
}

static void do_register_and_send(void* data) {
    (void)data;

    /* 注册消息回调 */
    printf("[init] registering message callbacks ...\n");
    nim_talk_reg_ack_cb("", on_send_ack_callback, NULL);
    nim_talk_reg_receive_cb("", on_receive_msg_callback, NULL);
    printf("[init] callbacks registered\n");

    do_send_message(NULL);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Options:\n"
        "  --appkey     <APPKEY>   Application key\n"
        "  --account    <ACCOUNT>  User account (sender)\n"
        "  --token      <TOKEN>    Login token\n"
        "  --assist-account <ACCOUNT>  Assist test account (recipient, must differ from --account)\n"
        "  --message    <TEXT>     Message text (default: \"Hello from NIM SDK!\")\n"
        "  --env-dir    <DIR>      Directory containing .env / .env.local\n"
        "  --help                  Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  cp .env.example .env.local   # fill in your credentials\n"
        "  ./%s --assist-account TARGET_ACCOUNT\n",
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
    const char* cli_message = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc) {
            cli_assist_account = argv[++i];
        } else if (strcmp(argv[i], "--message") == 0 && i + 1 < argc) {
            cli_message = argv[++i];
        }
    }

    g_to_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);
    g_message_text = cli_message ? cli_message : "Hello from NIM SDK!";

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_to_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Send/Receive Message Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_to_account);
    printf("  message:    %s\n", g_message_text);

    if (nim_sample_init(&args, "messaging_sample", "messaging_sample_db_key_00") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_send, 30000);
}
