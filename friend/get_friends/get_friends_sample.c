/**
 * @file get_friends_sample.c
 * @brief NIM SDK 获取好友列表/更新备注示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 获取缓存好友列表、更新好友备注名、查询好友关系。
 *   登录成功后，先获取缓存好友列表并打印，然后更新指定好友的备注名，
 *   再使用同步接口查询该好友的好友关系状态，最后登出并清理 SDK。
 *
 * 涉及接口：
 *   - nim_client_init                  初始化 SDK
 *   - nim_client_login                 登录
 *   - nim_friend_get_list              获取缓存好友列表
 *   - nim_friend_update                更新好友资料（备注名）
 *   - nim_friend_query_friendship_block 查询好友关系（同步）
 *   - nim_client_logout                登出
 *   - nim_client_cleanup               清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account, --alias
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./get_friends_sample --assist-account TARGET_ACCOUNT --alias "My Best Friend"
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
static const char* g_alias = NULL;

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_get_friend_list(void* data);
static void do_update_friend(void* data);
static void do_query_friendship(void* data);

/* ------------------------------------------------------------------ */
/*  Get friend list callback                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    char friend_list_json[8192];
} get_list_event_t;

/**
 * 主线程处理获取好友列表结果
 */
static void handle_get_list_result(void* data) {
    get_list_event_t* ev = (get_list_event_t*)data;

    printf("\n[get-list] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->res_code == kNIMResSuccess) {
        if (ev->friend_list_json[0] != '\0') {
            cJSON* root = cJSON_Parse(ev->friend_list_json);
            if (root) {
                cJSON* list = cJSON_GetObjectItemCaseSensitive(root, kNIMFriendKey);
                if (cJSON_IsArray(list)) {
                    int count = cJSON_GetArraySize(list);
                    printf("[get-list] found %d friend(s):\n", count);

                    for (int i = 0; i < count; i++) {
                        cJSON* friend_item = cJSON_GetArrayItem(list, i);
                        if (!friend_item)
                            continue;

                        const char* accid = "";
                        int flag = 0;
                        const char* alias = "";
                        long long create_time = 0;

                        cJSON* field = cJSON_GetObjectItemCaseSensitive(friend_item, kNIMFriendKeyAccid);
                        if (cJSON_IsString(field) && field->valuestring)
                            accid = field->valuestring;

                        field = cJSON_GetObjectItemCaseSensitive(friend_item, kNIMFriendKeyFlag);
                        if (cJSON_IsNumber(field))
                            flag = field->valueint;

                        field = cJSON_GetObjectItemCaseSensitive(friend_item, kNIMFriendKeyAlias);
                        if (cJSON_IsString(field) && field->valuestring)
                            alias = field->valuestring;

                        field = cJSON_GetObjectItemCaseSensitive(friend_item, kNIMFriendKeyCreateTime);
                        if (cJSON_IsNumber(field))
                            create_time = (long long)field->valuedouble;

                        printf("  [%d] accid=%s  flag=%d(%s)  alias=%s  created=%lld\n", i, accid, flag,
                            flag == kNIMFriendFlagNormal ? "friend" : "stranger", alias[0] != '\0' ? alias : "(none)",
                            create_time);
                    }
                } else {
                    printf("[get-list] empty friend list\n");
                }
                cJSON_Delete(root);
            }
        } else {
            printf("[get-list] empty friend list\n");
        }

        /* 获取列表后更新好友备注 */
        nim_loop_post_delayed(do_update_friend, NULL, 500);
    } else {
        fprintf(stderr, "[get-list] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 获取好友列表回调（后台线程）
 */
static void on_get_list_callback(int res_code,
    const char* friend_list_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    get_list_event_t* ev = (get_list_event_t*)calloc(1, sizeof(get_list_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    if (friend_list_json)
        snprintf(ev->friend_list_json, sizeof(ev->friend_list_json), "%s", friend_list_json);

    nim_loop_post(handle_get_list_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Update friend callback                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
} friend_opt_event_t;

/**
 * 主线程处理更新好友结果
 */
static void handle_update_result(void* data) {
    friend_opt_event_t* ev = (friend_opt_event_t*)data;

    printf("\n[update] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->res_code == kNIMResSuccess) {
        printf("[update] friend alias updated successfully!\n");
    } else {
        fprintf(stderr, "[update] failed to update friend: code=%d (%s)\n", ev->res_code,
            nim_sample_res_code_str(ev->res_code));
    }

    /* 更新后查询好友关系 */
    nim_loop_post_delayed(do_query_friendship, NULL, 500);

    free(ev);
}

/**
 * SDK 更新好友回调（后台线程）
 */
static void on_update_callback(int res_code, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    friend_opt_event_t* ev = (friend_opt_event_t*)calloc(1, sizeof(friend_opt_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    nim_loop_post(handle_update_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_get_friend_list(void* data) {
    (void)data;
    printf("\n[get-list] getting cached friend list ...\n");
    nim_friend_get_list("", on_get_list_callback, NULL);
}

static void do_update_friend(void* data) {
    (void)data;

    printf("\n[update] updating alias for '%s' to '%s' ...\n", g_assist_account, g_alias);

    /* 构造好友资料 JSON：{"accid": "xxx", "alias": "yyy"} */
    cJSON* friend_json = cJSON_CreateObject();
    if (!friend_json) {
        fprintf(stderr, "[update] failed to create JSON\n");
        nim_loop_post_delayed(do_query_friendship, NULL, 500);
        return;
    }

    cJSON_AddStringToObject(friend_json, kNIMFriendKeyAccid, g_assist_account);
    cJSON_AddStringToObject(friend_json, kNIMFriendKeyAlias, g_alias);

    char* json_str = cJSON_PrintUnformatted(friend_json);
    cJSON_Delete(friend_json);

    if (!json_str) {
        fprintf(stderr, "[update] failed to print JSON\n");
        nim_loop_post_delayed(do_query_friendship, NULL, 500);
        return;
    }

    nim_friend_update(json_str, "", on_update_callback, NULL);
    free(json_str);
}

static void do_query_friendship(void* data) {
    (void)data;

    printf("\n[query] querying friendship with '%s' (sync) ...\n", g_assist_account);

    bool is_friend = nim_friend_query_friendship_block(g_assist_account, "");

    printf("[query] '%s' is %s\n", g_assist_account, is_friend ? "a friend (mutual)" : "NOT a friend");

    nim_sample_set_result(0);
    nim_sample_logout_and_exit(NULL);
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
        "  --assist-account <ACCOUNT>  Target account to update alias / query friendship\n"
        "  --alias      <ALIAS>    Alias to set for the target friend (default: \"My Best Friend\")\n"
        "  --env-dir    <DIR>      Directory containing .env / .env.local\n"
        "  --help                  Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  cp .env.example .env.local   # fill in your credentials\n"
        "  ./%s --assist-account TARGET_ACCOUNT --alias \"My Best Friend\"\n",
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
    const char* cli_alias = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc) {
            cli_assist_account = argv[++i];
        } else if (strcmp(argv[i], "--alias") == 0 && i + 1 < argc) {
            cli_alias = argv[++i];
        }
    }

    g_assist_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);
    g_alias = cli_alias ? cli_alias : "My Best Friend";

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_assist_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Get Friends / Update Alias Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);
    printf("  alias:      %s\n", g_alias);

    if (nim_sample_init(&args, "get_friends_sample", "get_friends_sample_db_key_0") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_get_friend_list, 30000);
}
