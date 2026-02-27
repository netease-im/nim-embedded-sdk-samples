/**
 * @file send_media_sample.c
 * @brief NIM SDK 发送图片/视频消息示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 发送 P2P 图片或视频消息。
 *   登录成功后，注册消息接收回调和发送回执回调，构造带本地文件路径的
 *   图片/视频消息并发送，展示上传进度与发送结果，等待可能的回复消息后登出。
 *
 * 涉及接口：
 *   - nim_client_init        初始化 SDK
 *   - nim_client_login       登录
 *   - nim_talk_reg_ack_cb    注册发送消息回执回调
 *   - nim_talk_reg_receive_cb 注册接收消息回调
 *   - nim_talk_send_msg      发送消息（自动上传本地资源）
 *   - nim_tool_get_uuid      生成消息客户端 ID
 *   - nim_global_free_buf    释放 SDK 内部分配的内存
 *   - nim_client_logout      登出
 *   - nim_client_cleanup     清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account, --file, --type
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT, NIM_MEDIA_FILE, NIM_MEDIA_TYPE
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./send_media_sample --assist-account TARGET_ACCOUNT --file /path/to/image.jpg
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_global.h"
#include "nim_msglog_def.h"
#include "nim_nos_def.h"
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
static const char* g_file_path = NULL;
static int g_media_type = 0;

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

static const char* basename_from_path(const char* path) {
    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    const char* pos = slash > backslash ? slash : backslash;
    return pos ? pos + 1 : path;
}

static int has_extension(const char* path, const char* ext) {
    size_t path_len = strlen(path);
    size_t ext_len = strlen(ext);
    if (path_len < ext_len)
        return 0;
    const char* tail = path + path_len - ext_len;
    for (size_t i = 0; i < ext_len; i++) {
        char a = tail[i];
        char b = ext[i];
        if (a >= 'A' && a <= 'Z')
            a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = (char)(b - 'A' + 'a');
        if (a != b)
            return 0;
    }
    return 1;
}

static int detect_media_type(const char* file_path) {
    if (has_extension(file_path, ".jpg") || has_extension(file_path, ".jpeg") || has_extension(file_path, ".png")
        || has_extension(file_path, ".gif") || has_extension(file_path, ".bmp")) {
        return kNIMMessageTypeImage;
    }
    if (has_extension(file_path, ".mp4") || has_extension(file_path, ".avi") || has_extension(file_path, ".mov")
        || has_extension(file_path, ".mkv") || has_extension(file_path, ".wmv")) {
        return kNIMMessageTypeVideo;
    }
    return 0;
}

static char* build_image_message(const char* to_account, const char* local_file_path) {
    const char* uuid_raw = nim_tool_get_uuid();
    if (!uuid_raw)
        return NULL;

    char uuid[128];
    snprintf(uuid, sizeof(uuid), "%s", uuid_raw);
    nim_global_free_buf((void*)uuid_raw);

    cJSON* attach = cJSON_CreateObject();
    if (!attach)
        return NULL;

    cJSON_AddNumberToObject(attach, kNIMImgMsgKeyWidth, 800);
    cJSON_AddNumberToObject(attach, kNIMImgMsgKeyHeight, 600);
    cJSON_AddStringToObject(attach, kNIMImgMsgKeyDisplayName, basename_from_path(local_file_path));

    char* attach_str = cJSON_PrintUnformatted(attach);
    cJSON_Delete(attach);
    if (!attach_str)
        return NULL;

    cJSON* msg = cJSON_CreateObject();
    if (!msg) {
        free(attach_str);
        return NULL;
    }

    cJSON_AddNumberToObject(msg, kNIMMsgKeyToType, kNIMSessionTypeP2P);
    cJSON_AddStringToObject(msg, kNIMMsgKeyToAccount, to_account);
    cJSON_AddNumberToObject(msg, kNIMMsgKeyType, kNIMMessageTypeImage);
    cJSON_AddStringToObject(msg, kNIMMsgKeyBody, "");
    cJSON_AddStringToObject(msg, kNIMMsgKeyAttach, attach_str);
    cJSON_AddStringToObject(msg, kNIMMsgKeyClientMsgid, uuid);
    cJSON_AddStringToObject(msg, kNIMMsgKeyLocalFilePath, local_file_path);

    char* json_str = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);
    free(attach_str);
    return json_str;
}

static char* build_video_message(const char* to_account, const char* local_file_path) {
    const char* uuid_raw = nim_tool_get_uuid();
    if (!uuid_raw)
        return NULL;

    char uuid[128];
    snprintf(uuid, sizeof(uuid), "%s", uuid_raw);
    nim_global_free_buf((void*)uuid_raw);

    cJSON* attach = cJSON_CreateObject();
    if (!attach)
        return NULL;

    cJSON_AddNumberToObject(attach, kNIMVideoMsgKeyDuration, 0);
    cJSON_AddNumberToObject(attach, kNIMVideoMsgKeyWidth, 1280);
    cJSON_AddNumberToObject(attach, kNIMVideoMsgKeyHeight, 720);
    cJSON_AddStringToObject(attach, kNIMVideoMsgKeyDisplayName, basename_from_path(local_file_path));

    char* attach_str = cJSON_PrintUnformatted(attach);
    cJSON_Delete(attach);
    if (!attach_str)
        return NULL;

    cJSON* msg = cJSON_CreateObject();
    if (!msg) {
        free(attach_str);
        return NULL;
    }

    cJSON_AddNumberToObject(msg, kNIMMsgKeyToType, kNIMSessionTypeP2P);
    cJSON_AddStringToObject(msg, kNIMMsgKeyToAccount, to_account);
    cJSON_AddNumberToObject(msg, kNIMMsgKeyType, kNIMMessageTypeVideo);
    cJSON_AddStringToObject(msg, kNIMMsgKeyBody, "");
    cJSON_AddStringToObject(msg, kNIMMsgKeyAttach, attach_str);
    cJSON_AddStringToObject(msg, kNIMMsgKeyClientMsgid, uuid);
    cJSON_AddStringToObject(msg, kNIMMsgKeyLocalFilePath, local_file_path);

    char* json_str = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);
    free(attach_str);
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

static void handle_receive_msg(void* data) {
    receive_msg_event_t* ev = (receive_msg_event_t*)data;
    printf("\n[recv] message received!\n");
    printf("  from:    %s\n", ev->from_account);
    printf("  type:    %s (%d)\n", msg_type_str(ev->msg_type), ev->msg_type);
    printf("  body:    %s\n", ev->body);
    printf("  time:    %lld\n", ev->time);
    free(ev);
}

static void on_receive_msg_callback(const char* content, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    cJSON* root = cJSON_Parse(content);
    if (!root)
        return;

    cJSON* msg_content = cJSON_GetObjectItemCaseSensitive(root, kNIMMsgKeyLocalReceiveMsgContent);
    cJSON* msg = msg_content ? cJSON_Parse(msg_content->valuestring) : NULL;
    if (!msg) {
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
/*  Upload progress callback                                           */
/* ------------------------------------------------------------------ */

static void on_upload_progress(int64_t uploaded_size, int64_t file_size, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    if (file_size > 0) {
        int percent = (int)(uploaded_size * 100 / file_size);
        printf("\r[upload] progress: %lld / %lld bytes (%d%%)", (long long)uploaded_size, (long long)file_size, percent);
        fflush(stdout);
        if (uploaded_size >= file_size)
            printf("\n");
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

static void handle_send_ack(void* data) {
    send_ack_event_t* ev = (send_ack_event_t*)data;

    printf("\n[send-ack] send result: code=%d (%s)\n", ev->rescode, nim_sample_res_code_str(ev->rescode));
    printf("  msg_id:  %s\n", ev->msg_id);
    printf("  talk_id: %s\n", ev->talk_id);

    if (ev->rescode == kNIMResSuccess) {
        printf("\n[send] media message sent successfully! Waiting 5s for incoming messages ...\n");
        nim_sample_set_result(0);
        nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 5000);
    } else {
        fprintf(stderr, "\n[send] message send failed: code=%d (%s)\n", ev->rescode, nim_sample_res_code_str(ev->rescode));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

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

static void do_send_media(void* data) {
    (void)data;

    int resolved_type = g_media_type;
    if (resolved_type == 0)
        resolved_type = detect_media_type(g_file_path);

    if (resolved_type != kNIMMessageTypeImage && resolved_type != kNIMMessageTypeVideo) {
        fprintf(stderr, "[send] unable to determine media type from file: %s\n", g_file_path);
        nim_sample_logout_and_exit(NULL);
        return;
    }

    printf("\n[send] sending %s message to '%s' with file: %s\n", msg_type_str(resolved_type), g_to_account, g_file_path);

    char* msg_json = NULL;
    if (resolved_type == kNIMMessageTypeImage) {
        msg_json = build_image_message(g_to_account, g_file_path);
    } else {
        msg_json = build_video_message(g_to_account, g_file_path);
    }

    if (!msg_json) {
        fprintf(stderr, "[send] failed to build media message JSON\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    nim_talk_send_msg(msg_json, "", on_upload_progress, NULL);
    free(msg_json);
}

static void do_register_and_send(void* data) {
    (void)data;

    printf("[init] registering message callbacks ...\n");
    nim_talk_reg_ack_cb("", on_send_ack_callback, NULL);
    nim_talk_reg_receive_cb("", on_receive_msg_callback, NULL);
    printf("[init] callbacks registered\n");

    do_send_media(NULL);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Options:\n"
        "  --appkey         <APPKEY>    Application key\n"
        "  --account        <ACCOUNT>   User account (sender)\n"
        "  --token          <TOKEN>     Login token\n"
        "  --assist-account <ACCOUNT>   Assist test account (recipient, must differ from --account)\n"
        "  --file           <PATH>      Local media file path (required, UTF-8)\n"
        "  --type           <TYPE>      Media type: image | video (optional, default auto)\n"
        "  --env-dir        <DIR>       Directory containing .env / .env.local\n"
        "  --help                       Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  cp .env.example .env.local   # fill in your credentials\n"
        "  ./%s --assist-account TARGET_ACCOUNT --file ./media.jpg\n",
        prog,
        prog);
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

    const char* cli_assist_account = NULL;
    const char* cli_file = NULL;
    const char* cli_type = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc) {
            cli_assist_account = argv[++i];
        } else if (strcmp(argv[i], "--file") == 0 && i + 1 < argc) {
            cli_file = argv[++i];
        } else if (strcmp(argv[i], "--type") == 0 && i + 1 < argc) {
            cli_type = argv[++i];
        }
    }

    g_to_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);
    g_file_path = cli_file ? cli_file : nim_env_get("NIM_MEDIA_FILE", NULL);
    if (cli_type) {
        if (strcmp(cli_type, "image") == 0) {
            g_media_type = kNIMMessageTypeImage;
        } else if (strcmp(cli_type, "video") == 0) {
            g_media_type = kNIMMessageTypeVideo;
        } else {
            fprintf(stderr, "Error: invalid --type value: %s (expected image or video)\n", cli_type);
            return 1;
        }
    } else {
        const char* env_type = nim_env_get("NIM_MEDIA_TYPE", NULL);
        if (env_type) {
            if (strcmp(env_type, "image") == 0) {
                g_media_type = kNIMMessageTypeImage;
            } else if (strcmp(env_type, "video") == 0) {
                g_media_type = kNIMMessageTypeVideo;
            }
        }
    }

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_to_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }
    if (!g_file_path) {
        fprintf(stderr, "Error: missing --file <path> (or NIM_MEDIA_FILE)\n");
        return 1;
    }

    printf("NIM SDK Send Media Message Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_to_account);
    printf("  file:       %s\n", g_file_path);
    if (g_media_type == kNIMMessageTypeImage)
        printf("  type:       image\n");
    else if (g_media_type == kNIMMessageTypeVideo)
        printf("  type:       video\n");
    else
        printf("  type:       auto\n");

    if (nim_sample_init(&args, "send_media_sample", "send_media_sample_db_key_00") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_send, 60000);
}
