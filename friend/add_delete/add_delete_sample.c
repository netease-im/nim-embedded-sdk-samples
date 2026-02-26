/**
 * @file add_delete_sample.c
 * @brief NIM SDK 添加/删除好友示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 添加好友、获取好友资料、删除好友。
 *   登录成功后，注册好友变更通知回调，直接添加指定用户为好友，
 *   等待添加成功后获取该好友的资料并打印，然后删除好友，最后登出并清理 SDK。
 *
 * 涉及接口：
 *   - nim_client_init            初始化 SDK
 *   - nim_client_login           登录
 *   - nim_friend_reg_changed_cb  注册好友变更通知回调
 *   - nim_friend_request         添加好友（直接添加）
 *   - nim_friend_get_profile     获取好友资料
 *   - nim_friend_delete          删除好友
 *   - nim_client_logout          登出
 *   - nim_client_cleanup         清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./add_delete_sample --assist-account TARGET_ACCOUNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_friend.h"
#include "nim_friend_def.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_assist_account = NULL;

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static const char* friend_change_type_str(int type) {
    switch (type) {
        case kNIMFriendChangeTypeRequest:
            return "request";
        case kNIMFriendChangeTypeDel:
            return "delete";
        case kNIMFriendChangeTypeUpdate:
            return "update";
        case kNIMFriendChangeTypeSyncList:
            return "sync_list";
        default:
            return "unknown";
    }
}

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_add_friend(void* data);
static void do_get_profile(void* data);
static void do_delete_friend(void* data);

/* ------------------------------------------------------------------ */
/*  Friend change notification callback                                */
/* ------------------------------------------------------------------ */

typedef struct {
    int change_type;
    char result_json[4096];
} friend_change_event_t;

/**
 * 主线程处理好友变更通知
 */
static void handle_friend_change(void* data) {
    friend_change_event_t* ev = (friend_change_event_t*)data;

    printf("\n[friend-change] type=%s(%d)\n", friend_change_type_str(ev->change_type), ev->change_type);

    if (ev->result_json[0] != '\0') {
        cJSON* root = cJSON_Parse(ev->result_json);
        if (root) {
            char* pretty = cJSON_Print(root);
            if (pretty) {
                printf("  detail: %s\n", pretty);
                free(pretty);
            }
            cJSON_Delete(root);
        }
    }

    free(ev);
}

/**
 * SDK 好友变更通知回调（后台线程）
 */
static void on_friend_change_callback(enum NIMFriendChangeType type,
    const char* result_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    friend_change_event_t* ev = (friend_change_event_t*)calloc(1, sizeof(friend_change_event_t));
    if (!ev)
        return;

    ev->change_type = (int)type;
    if (result_json)
        snprintf(ev->result_json, sizeof(ev->result_json), "%s", result_json);

    nim_loop_post(handle_friend_change, ev);
}

/* ------------------------------------------------------------------ */
/*  Add friend callback                                                */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
} friend_opt_event_t;

/**
 * 主线程处理添加好友结果
 */
static void handle_add_friend_result(void* data) {
    friend_opt_event_t* ev = (friend_opt_event_t*)data;

    printf("\n[add-friend] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->res_code == kNIMResSuccess) {
        printf("[add-friend] friend added successfully!\n");
        nim_loop_post_delayed(do_get_profile, NULL, 500);
    } else {
        fprintf(stderr, "[add-friend] failed to add friend: code=%d (%s)\n", ev->res_code,
            nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 添加好友回调（后台线程）
 */
static void on_add_friend_callback(int res_code, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    friend_opt_event_t* ev = (friend_opt_event_t*)calloc(1, sizeof(friend_opt_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    nim_loop_post(handle_add_friend_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Get profile callback                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    char accid[256];
    int flag;
    int be_flag;
    char alias[256];
    long long create_time;
    long long update_time;
    bool has_profile;
} friend_profile_event_t;

/**
 * 主线程处理获取好友资料结果
 */
static void handle_get_profile_result(void* data) {
    friend_profile_event_t* ev = (friend_profile_event_t*)data;

    if (ev->has_profile) {
        printf("\n[get-profile] friend profile:\n");
        printf("  accid:        %s\n", ev->accid);
        printf(
            "  flag:         %d (%s)\n", ev->flag, ev->flag == kNIMFriendFlagNormal ? "normal friend" : "not friend");
        printf("  beflag:       %d\n", ev->be_flag);
        printf("  alias:        %s\n", ev->alias[0] != '\0' ? ev->alias : "(none)");
        printf("  create_time:  %lld\n", ev->create_time);
        printf("  update_time:  %lld\n", ev->update_time);
    } else {
        printf("\n[get-profile] no profile found for '%s'\n", ev->accid);
    }

    nim_loop_post_delayed(do_delete_friend, NULL, 1000);

    free(ev);
}

/**
 * SDK 获取好友资料回调（后台线程）
 */
static void on_get_profile_callback(const char* accid,
    const char* friend_profile_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    friend_profile_event_t* ev = (friend_profile_event_t*)calloc(1, sizeof(friend_profile_event_t));
    if (!ev)
        return;

    if (accid)
        snprintf(ev->accid, sizeof(ev->accid), "%s", accid);

    if (friend_profile_json && friend_profile_json[0] != '\0') {
        cJSON* root = cJSON_Parse(friend_profile_json);
        if (root) {
            ev->has_profile = true;

            cJSON* item = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKeyAccid);
            if (cJSON_IsString(item) && item->valuestring)
                snprintf(ev->accid, sizeof(ev->accid), "%s", item->valuestring);

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKeyFlag);
            if (cJSON_IsNumber(item))
                ev->flag = item->valueint;

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKeyBeFlag);
            if (cJSON_IsNumber(item))
                ev->be_flag = item->valueint;

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKeyAlias);
            if (cJSON_IsString(item) && item->valuestring)
                snprintf(ev->alias, sizeof(ev->alias), "%s", item->valuestring);

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKeyCreateTime);
            if (cJSON_IsNumber(item))
                ev->create_time = (long long)item->valuedouble;

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKeyUpdateTime);
            if (cJSON_IsNumber(item))
                ev->update_time = (long long)item->valuedouble;

            cJSON_Delete(root);
        }
    }

    nim_loop_post(handle_get_profile_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Delete friend callback                                             */
/* ------------------------------------------------------------------ */

/**
 * 主线程处理删除好友结果
 */
static void handle_delete_friend_result(void* data) {
    friend_opt_event_t* ev = (friend_opt_event_t*)data;

    printf("\n[delete-friend] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->res_code == kNIMResSuccess) {
        printf("[delete-friend] friend deleted successfully!\n");
        nim_sample_set_result(0);
    } else {
        fprintf(stderr, "[delete-friend] failed to delete friend: code=%d (%s)\n", ev->res_code,
            nim_sample_res_code_str(ev->res_code));
    }

    nim_sample_logout_and_exit(NULL);

    free(ev);
}

/**
 * SDK 删除好友回调（后台线程）
 */
static void on_delete_friend_callback(int res_code, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    friend_opt_event_t* ev = (friend_opt_event_t*)calloc(1, sizeof(friend_opt_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    nim_loop_post(handle_delete_friend_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_add_friend(void* data) {
    (void)data;
    printf("\n[add-friend] adding '%s' as friend (direct add) ...\n", g_assist_account);
    nim_friend_request(
        g_assist_account, kNIMVerifyTypeAdd, "Hello, let's be friends!", "", on_add_friend_callback, NULL);
}

static void do_get_profile(void* data) {
    (void)data;
    printf("\n[get-profile] getting profile for '%s' ...\n", g_assist_account);
    nim_friend_get_profile(g_assist_account, "", on_get_profile_callback, NULL);
}

static void do_delete_friend(void* data) {
    (void)data;
    printf("\n[delete-friend] deleting friend '%s' ...\n", g_assist_account);
    nim_friend_delete(g_assist_account, "", on_delete_friend_callback, NULL);
}

static void do_register_and_add(void* data) {
    (void)data;
    printf("[init] registering friend change callback ...\n");
    nim_friend_reg_changed_cb("", on_friend_change_callback, NULL);
    printf("[init] callback registered\n");
    do_add_friend(NULL);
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
        "  --account    <ACCOUNT>  User account\n"
        "  --token      <TOKEN>    Login token\n"
        "  --assist-account <ACCOUNT>  Target account to add/delete as friend\n"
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
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc) {
            cli_assist_account = argv[++i];
        }
    }

    g_assist_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_assist_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Add/Delete Friend Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);

    if (nim_sample_init(&args, "add_delete_friend_sample", "add_del_friend_sample_db_00") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_add, 30000);
}
