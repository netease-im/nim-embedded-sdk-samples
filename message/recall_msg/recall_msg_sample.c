/**
 * @file recall_msg_sample.c
 * @brief NIM SDK 撤回消息示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 撤回一条已发送的 P2P 文本消息。
 *   登录成功后，先发送一条文本消息，等待发送成功回执后延迟 2 秒撤回该消息，
 *   并通过注册撤回通知回调来接收撤回结果，然后登出并清理 SDK。
 *
 * 涉及接口：
 *   - nim_client_init            初始化 SDK
 *   - nim_client_login           登录
 *   - nim_talk_reg_ack_cb        注册发送消息回执回调
 *   - nim_talk_send_msg          发送消息
 *   - nim_talk_recall_msg        撤回消息
 *   - nim_talk_reg_recall_msg_cb 注册撤回消息通知回调
 *   - nim_tool_get_uuid          生成消息客户端 ID
 *   - nim_global_free_buf        释放 SDK 内部分配的内存
 *   - nim_client_logout          登出
 *   - nim_client_cleanup         清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account, --message
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./recall_msg_sample --assist-account TARGET_ACCOUNT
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

/** 保存已发送消息的 JSON，用于撤回时传入 */
static char g_sent_msg_json[8192] = {0};

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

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
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_send_message(void* data);
static void do_recall_message(void* data);

/* ------------------------------------------------------------------ */
/*  Recall message callback                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    int rescode;
    char msg_id[128];
    char from_id[256];
    char to_id[256];
    char notify[1024];
} recall_event_t;

/**
 * 主线程处理撤回结果
 */
static void handle_recall_result(void* data) {
    recall_event_t* ev = (recall_event_t*)data;

    if (ev->rescode == kNIMResSuccess) {
        printf("\n[recall] message recalled successfully!\n");
        printf("  msg_id:  %s\n", ev->msg_id);
        printf("  from:    %s\n", ev->from_id);
        printf("  to:      %s\n", ev->to_id);
        if (ev->notify[0] != '\0')
            printf("  notify:  %s\n", ev->notify);
        nim_sample_set_result(0);
    } else {
        fprintf(stderr, "\n[recall] message recall failed: code=%d (%s)\n", ev->rescode,
            nim_sample_res_code_str(ev->rescode));
    }

    /* 撤回完成后登出 */
    nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 1000);

    free(ev);
}

/**
 * SDK 撤回消息回调（后台线程）
 *
 * 回调签名: void(int rescode, const char* content, const char* json_extension, const void* user_data)
 *
 * content 为 json string array，每个元素包含撤回通知信息：
 * [{
 *   "to_type": 0,
 *   "from_id": "sender_account",
 *   "to_id": "receiver_account",
 *   "msg_id": "client_msg_id",
 *   "notify": "custom notify text",
 *   "time": 1234567890000,
 *   "feature": 0,
 *   "msg_exist": true,
 *   "msg_time": 1234567890000,
 *   "operator_id": "operator_account"
 * }]
 */
static void on_recall_msg_callback(int rescode,
    const char* content,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    recall_event_t* ev = (recall_event_t*)calloc(1, sizeof(recall_event_t));
    if (!ev)
        return;

    ev->rescode = rescode;

    if (content) {
        /* content 是一个 json array */
        cJSON* arr = cJSON_Parse(content);
        if (arr && cJSON_IsArray(arr)) {
            cJSON* first = cJSON_GetArrayItem(arr, 0);
            if (first) {
                cJSON* item = cJSON_GetObjectItemCaseSensitive(first, kNIMRecallMsgKeyMsgId);
                if (cJSON_IsString(item) && item->valuestring)
                    snprintf(ev->msg_id, sizeof(ev->msg_id), "%s", item->valuestring);

                item = cJSON_GetObjectItemCaseSensitive(first, kNIMRecallMsgKeyFromAccID);
                if (cJSON_IsString(item) && item->valuestring)
                    snprintf(ev->from_id, sizeof(ev->from_id), "%s", item->valuestring);

                item = cJSON_GetObjectItemCaseSensitive(first, kNIMRecallMsgKeyToAccID);
                if (cJSON_IsString(item) && item->valuestring)
                    snprintf(ev->to_id, sizeof(ev->to_id), "%s", item->valuestring);

                item = cJSON_GetObjectItemCaseSensitive(first, kNIMRecallMsgKeyNotify);
                if (cJSON_IsString(item) && item->valuestring)
                    snprintf(ev->notify, sizeof(ev->notify), "%s", item->valuestring);
            }
        }
        if (arr)
            cJSON_Delete(arr);
    }

    nim_loop_post(handle_recall_result, ev);
}

/**
 * SDK 撤回消息通知回调（后台线程）
 *
 * 全局注册的撤回通知回调，当收到其他人撤回消息的通知时触发。
 * 在本示例中，由于是自己撤回自己的消息，该回调主要用于演示注册方式。
 */
static void on_recall_notification_callback(int rescode,
    const char* content,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    printf("[recall-notify] received recall notification: rescode=%d\n", rescode);

    if (content) {
        cJSON* arr = cJSON_Parse(content);
        if (arr && cJSON_IsArray(arr)) {
            int count = cJSON_GetArraySize(arr);
            for (int i = 0; i < count; i++) {
                cJSON* item = cJSON_GetArrayItem(arr, i);
                cJSON* msg_id = cJSON_GetObjectItemCaseSensitive(item, kNIMRecallMsgKeyMsgId);
                cJSON* oper = cJSON_GetObjectItemCaseSensitive(item, kNIMRecallMsgKeyOpeAccID);
                printf("  [%d] msg_id=%s, operator=%s\n", i,
                    (cJSON_IsString(msg_id) && msg_id->valuestring) ? msg_id->valuestring : "N/A",
                    (cJSON_IsString(oper) && oper->valuestring) ? oper->valuestring : "N/A");
            }
        }
        if (arr)
            cJSON_Delete(arr);
    }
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
        printf("\n[send] message sent successfully! Will recall in 2 seconds ...\n");
        /* 延迟 2 秒后撤回消息 */
        nim_loop_post_delayed(do_recall_message, NULL, 2000);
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

    /* 保存消息 JSON 用于后续撤回 */
    snprintf(g_sent_msg_json, sizeof(g_sent_msg_json), "%s", msg_json);

    nim_talk_send_msg(msg_json, "", NULL, NULL);
    free(msg_json);
}

static void do_recall_message(void* data) {
    (void)data;

    if (g_sent_msg_json[0] == '\0') {
        fprintf(stderr, "[recall] no message to recall\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    printf("\n[recall] recalling message ...\n");

    /*
     * nim_talk_recall_msg 参数说明：
     *   json_msg       - 要撤回的消息体 JSON（与发送时相同的消息结构）
     *   notify         - 自定义撤回通知文案，对方收到撤回通知时可展示
     *   json_extension - 扩展参数（目前不需要，传空字符串）
     *   cb             - 撤回结果回调函数
     *   user_data      - 自定义用户数据
     *
     * 注意：撤回时间超过服务器配置有效期（默认 2 分钟）会返回错误码 508
     */
    nim_talk_recall_msg(g_sent_msg_json, "the sender recalled a message", "", on_recall_msg_callback, NULL);
}

static void do_register_and_send(void* data) {
    (void)data;

    /* 注册回调 */
    printf("[init] registering callbacks ...\n");
    nim_talk_reg_ack_cb("", on_send_ack_callback, NULL);
    nim_talk_reg_recall_msg_cb("", on_recall_notification_callback, NULL);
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
        "  --message    <TEXT>     Message text (default: \"Hello, I will recall this!\")\n"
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
    g_message_text = cli_message ? cli_message : "Hello, I will recall this!";

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_to_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Recall Message Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_to_account);
    printf("  message:    %s\n", g_message_text);

    if (nim_sample_init(&args, "recall_msg_sample", "recall_sample_db_key_000000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_send, 30000);
}
