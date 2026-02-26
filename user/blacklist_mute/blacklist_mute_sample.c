/**
 * @file blacklist_mute_sample.c
 * @brief NIM SDK 黑名单/静音名单管理示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 管理黑名单和静音名单。
 *   登录成功后，注册用户特殊关系变更通知回调，依次执行：
 *   添加黑名单 → 添加静音 → 查询黑名单/静音列表 → 移除黑名单 → 移除静音 → 登出清理。
 *
 * 涉及接口：
 *   - nim_client_init                               初始化 SDK
 *   - nim_client_login                              登录
 *   - nim_user_reg_special_relationship_changed_cb  注册用户特殊关系变更通知回调
 *   - nim_user_set_black                            设置/取消黑名单
 *   - nim_user_set_mute                             设置/取消静音
 *   - nim_user_get_mute_blacklist                   获取黑名单/静音名单
 *   - nim_client_logout                             登出
 *   - nim_client_cleanup                            清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./blacklist_mute_sample --assist-account TARGET_ACCOUNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"
#include "nim_user.h"
#include "nim_user_def.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_assist_account = NULL;

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static const char* special_relation_change_type_str(int type) {
    switch (type) {
        case kNIMUserSpecialRelationshipChangeTypeMarkBlack:
            return "mark_black";
        case kNIMUserSpecialRelationshipChangeTypeMarkMute:
            return "mark_mute";
        case kNIMUserSpecialRelationshipChangeTypeSyncMuteAndBlackList:
            return "sync_list";
        default:
            return "unknown";
    }
}

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_set_black(void* data);
static void do_set_mute(void* data);
static void do_get_list(void* data);
static void do_unset_black(void* data);
static void do_unset_mute(void* data);

/* ------------------------------------------------------------------ */
/*  Special relationship change notification callback                  */
/* ------------------------------------------------------------------ */

typedef struct {
    int change_type;
    char result_json[4096];
} relation_change_event_t;

/**
 * 主线程处理用户特殊关系变更通知
 */
static void handle_relation_change(void* data) {
    relation_change_event_t* ev = (relation_change_event_t*)data;

    printf("\n[change-notify] type=%s(%d)\n", special_relation_change_type_str(ev->change_type), ev->change_type);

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
 * SDK 用户特殊关系变更通知回调（后台线程）
 */
static void on_relation_change_callback(enum NIMUserSpecialRelationshipChangeType type,
    const char* result_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    relation_change_event_t* ev = (relation_change_event_t*)calloc(1, sizeof(relation_change_event_t));
    if (!ev)
        return;

    ev->change_type = (int)type;
    if (result_json)
        snprintf(ev->result_json, sizeof(ev->result_json), "%s", result_json);

    nim_loop_post(handle_relation_change, ev);
}

/* ------------------------------------------------------------------ */
/*  Set black / set mute callback                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    char accid[256];
    bool opt;
    bool is_black_op; /* true = black operation, false = mute operation */
} user_opt_event_t;

/**
 * 主线程处理 set_black / set_mute 结果
 */
static void handle_set_black_result(void* data) {
    user_opt_event_t* ev = (user_opt_event_t*)data;

    printf("\n[set-black] result: code=%d (%s)  accid=%s  opt=%s\n", ev->res_code,
        nim_sample_res_code_str(ev->res_code), ev->accid, ev->opt ? "add" : "remove");

    if (ev->res_code == kNIMResSuccess) {
        printf("[set-black] blacklist operation succeeded!\n");
        if (ev->opt) {
            /* 添加黑名单成功 → 添加静音 */
            nim_loop_post_delayed(do_set_mute, NULL, 500);
        } else {
            /* 移除黑名单成功 → 移除静音 */
            nim_loop_post_delayed(do_unset_mute, NULL, 500);
        }
    } else {
        fprintf(stderr, "[set-black] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

static void handle_set_mute_result(void* data) {
    user_opt_event_t* ev = (user_opt_event_t*)data;

    printf("\n[set-mute] result: code=%d (%s)  accid=%s  opt=%s\n", ev->res_code, nim_sample_res_code_str(ev->res_code),
        ev->accid, ev->opt ? "add" : "remove");

    if (ev->res_code == kNIMResSuccess) {
        printf("[set-mute] mute operation succeeded!\n");
        if (ev->opt) {
            /* 添加静音成功 → 查询列表 */
            nim_loop_post_delayed(do_get_list, NULL, 500);
        } else {
            /* 移除静音成功 → 完成 */
            printf("\n[done] all operations completed successfully!\n");
            nim_sample_set_result(0);
            nim_sample_logout_and_exit(NULL);
        }
    } else {
        fprintf(stderr, "[set-mute] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK set_black 回调（后台线程）
 */
static void on_set_black_callback(int res_code,
    const char* accid,
    bool opt,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    user_opt_event_t* ev = (user_opt_event_t*)calloc(1, sizeof(user_opt_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    ev->opt = opt;
    ev->is_black_op = true;
    if (accid)
        snprintf(ev->accid, sizeof(ev->accid), "%s", accid);

    nim_loop_post(handle_set_black_result, ev);
}

/**
 * SDK set_mute 回调（后台线程）
 */
static void on_set_mute_callback(int res_code,
    const char* accid,
    bool opt,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    user_opt_event_t* ev = (user_opt_event_t*)calloc(1, sizeof(user_opt_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    ev->opt = opt;
    ev->is_black_op = false;
    if (accid)
        snprintf(ev->accid, sizeof(ev->accid), "%s", accid);

    nim_loop_post(handle_set_mute_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Get mute/blacklist callback                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    char list_json[8192];
} get_list_event_t;

/**
 * 主线程处理获取黑名单/静音列表结果
 */
static void handle_get_list_result(void* data) {
    get_list_event_t* ev = (get_list_event_t*)data;

    printf("\n[get-list] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->res_code == kNIMResSuccess) {
        if (ev->list_json[0] != '\0') {
            cJSON* root = cJSON_Parse(ev->list_json);
            if (root && cJSON_IsArray(root)) {
                int count = cJSON_GetArraySize(root);
                printf("[get-list] found %d entry(ies):\n", count);

                for (int i = 0; i < count; i++) {
                    cJSON* item = cJSON_GetArrayItem(root, i);
                    if (!item)
                        continue;

                    const char* accid = "";
                    int is_mute = 0;
                    int is_black = 0;

                    cJSON* field = cJSON_GetObjectItemCaseSensitive(item, kNIMSpecialRelationKeyAccid);
                    if (cJSON_IsString(field) && field->valuestring)
                        accid = field->valuestring;

                    field = cJSON_GetObjectItemCaseSensitive(item, kNIMSpecialRelationKeyIsMute);
                    if (cJSON_IsNumber(field))
                        is_mute = field->valueint;
                    else if (cJSON_IsBool(field))
                        is_mute = cJSON_IsTrue(field) ? 1 : 0;

                    field = cJSON_GetObjectItemCaseSensitive(item, kNIMSpecialRelationKeyIsBlackList);
                    if (cJSON_IsNumber(field))
                        is_black = field->valueint;
                    else if (cJSON_IsBool(field))
                        is_black = cJSON_IsTrue(field) ? 1 : 0;

                    printf("  [%d] accid=%s  is_black=%d  is_mute=%d\n", i, accid, is_black, is_mute);
                }

                cJSON_Delete(root);
            } else {
                printf("[get-list] empty list\n");
                if (root)
                    cJSON_Delete(root);
            }
        } else {
            printf("[get-list] empty list\n");
        }

        /* 查询列表成功 → 移除黑名单 */
        nim_loop_post_delayed(do_unset_black, NULL, 500);
    } else {
        fprintf(stderr, "[get-list] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK get_mute_blacklist 回调（后台线程）
 */
static void on_get_list_callback(int res_code,
    const char* black_list_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    get_list_event_t* ev = (get_list_event_t*)calloc(1, sizeof(get_list_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    if (black_list_json)
        snprintf(ev->list_json, sizeof(ev->list_json), "%s", black_list_json);

    nim_loop_post(handle_get_list_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_set_black(void* data) {
    (void)data;
    printf("\n[set-black] adding '%s' to blacklist ...\n", g_assist_account);
    nim_user_set_black(g_assist_account, true, "", on_set_black_callback, NULL);
}

static void do_set_mute(void* data) {
    (void)data;
    printf("\n[set-mute] adding '%s' to mute list ...\n", g_assist_account);
    nim_user_set_mute(g_assist_account, true, "", on_set_mute_callback, NULL);
}

static void do_get_list(void* data) {
    (void)data;
    printf("\n[get-list] querying blacklist and mute list ...\n");
    nim_user_get_mute_blacklist("", on_get_list_callback, NULL);
}

static void do_unset_black(void* data) {
    (void)data;
    printf("\n[set-black] removing '%s' from blacklist ...\n", g_assist_account);
    nim_user_set_black(g_assist_account, false, "", on_set_black_callback, NULL);
}

static void do_unset_mute(void* data) {
    (void)data;
    printf("\n[set-mute] removing '%s' from mute list ...\n", g_assist_account);
    nim_user_set_mute(g_assist_account, false, "", on_set_mute_callback, NULL);
}

static void do_register_and_start(void* data) {
    (void)data;
    printf("[init] registering special relationship change callback ...\n");
    nim_user_reg_special_relationship_changed_cb("", on_relation_change_callback, NULL);
    printf("[init] callback registered\n");
    do_set_black(NULL);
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
        "  --assist-account <ACCOUNT>  Target account to blacklist/mute\n"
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

    printf("NIM SDK Blacklist / Mute List Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);

    if (nim_sample_init(&args, "blacklist_mute_sample", "blacklist_mute_db_key_00000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_start, 30000);
}
