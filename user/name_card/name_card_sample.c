/**
 * @file name_card_sample.c
 * @brief NIM SDK 用户名片管理示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 管理用户名片（资料）。
 *   登录成功后，注册用户名片变更通知回调，依次执行：
 *   获取本地自己的名片 → 更新自己的名片 → 在线获取自己的名片（验证更新）
 *   → 在线获取另一用户的名片 → 登出清理。
 *
 * 涉及接口：
 *   - nim_client_init                          初始化 SDK
 *   - nim_client_login                         登录
 *   - nim_user_reg_user_name_card_changed_cb   注册用户名片变更通知回调
 *   - nim_user_get_user_name_card              获取本地缓存的用户名片
 *   - nim_user_update_my_user_name_card        更新自己的用户名片
 *   - nim_user_get_user_name_card_online       在线查询用户名片
 *   - nim_client_logout                        登出
 *   - nim_client_cleanup                       清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account, --nickname
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./name_card_sample --assist-account TARGET_ACCOUNT --nickname "My Nickname"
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

static const char* g_my_account = NULL;
static const char* g_assist_account = NULL;
static const char* g_nickname = NULL;

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

/**
 * 打印名片的所有可用字段
 */
static void print_name_card(const cJSON* card, const char* label) {
    if (!card) {
        printf("  %s: (null)\n", label);
        return;
    }

    const char* accid = "";
    const char* name = "";
    const char* icon = "";
    const char* sign = "";
    int gender = 0;
    const char* email = "";
    const char* birth = "";
    const char* mobile = "";
    long long create_time = 0;
    long long update_time = 0;

    cJSON* field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyAccid);
    if (cJSON_IsString(field) && field->valuestring)
        accid = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyName);
    if (cJSON_IsString(field) && field->valuestring)
        name = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyIcon);
    if (cJSON_IsString(field) && field->valuestring)
        icon = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeySign);
    if (cJSON_IsString(field) && field->valuestring)
        sign = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyGender);
    if (cJSON_IsNumber(field))
        gender = field->valueint;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyEmail);
    if (cJSON_IsString(field) && field->valuestring)
        email = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyBirth);
    if (cJSON_IsString(field) && field->valuestring)
        birth = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyMobile);
    if (cJSON_IsString(field) && field->valuestring)
        mobile = field->valuestring;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyCreateTime);
    if (cJSON_IsNumber(field))
        create_time = (long long)field->valuedouble;

    field = cJSON_GetObjectItemCaseSensitive(card, kNIMNameCardKeyUpdateTime);
    if (cJSON_IsNumber(field))
        update_time = (long long)field->valuedouble;

    printf("  %s:\n", label);
    printf("    accid:       %s\n", accid);
    printf("    name:        %s\n", name[0] != '\0' ? name : "(none)");
    printf("    icon:        %s\n", icon[0] != '\0' ? icon : "(none)");
    printf("    sign:        %s\n", sign[0] != '\0' ? sign : "(none)");
    printf("    gender:      %d\n", gender);
    printf("    email:       %s\n", email[0] != '\0' ? email : "(none)");
    printf("    birth:       %s\n", birth[0] != '\0' ? birth : "(none)");
    printf("    mobile:      %s\n", mobile[0] != '\0' ? mobile : "(none)");
    printf("    create_time: %lld\n", create_time);
    printf("    update_time: %lld\n", update_time);
}

/**
 * 构造 accids JSON 数组字符串，如 ["account1"]
 */
static char* build_accids_json(const char* accid) {
    cJSON* arr = cJSON_CreateArray();
    if (!arr)
        return NULL;
    cJSON_AddItemToArray(arr, cJSON_CreateString(accid));
    char* json_str = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return json_str;
}

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_get_my_card_local(void* data);
static void do_update_my_card(void* data);
static void do_get_my_card_online(void* data);
static void do_get_assist_card_online(void* data);

/* ------------------------------------------------------------------ */
/*  Name card change notification callback                             */
/* ------------------------------------------------------------------ */

typedef struct {
    char result_json[8192];
} card_change_event_t;

/**
 * 主线程处理用户名片变更通知
 */
static void handle_card_change(void* data) {
    card_change_event_t* ev = (card_change_event_t*)data;

    printf("\n[card-change] name card changed notification received\n");

    if (ev->result_json[0] != '\0') {
        cJSON* root = cJSON_Parse(ev->result_json);
        if (root && cJSON_IsArray(root)) {
            int count = cJSON_GetArraySize(root);
            printf("[card-change] %d card(s) changed:\n", count);
            for (int i = 0; i < count; i++) {
                cJSON* card = cJSON_GetArrayItem(root, i);
                char label[64];
                snprintf(label, sizeof(label), "card[%d]", i);
                print_name_card(card, label);
            }
            cJSON_Delete(root);
        } else {
            if (root)
                cJSON_Delete(root);
        }
    }

    free(ev);
}

/**
 * SDK 用户名片变更通知回调（后台线程）
 */
static void on_card_change_callback(const char* result_json, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    card_change_event_t* ev = (card_change_event_t*)calloc(1, sizeof(card_change_event_t));
    if (!ev)
        return;

    if (result_json)
        snprintf(ev->result_json, sizeof(ev->result_json), "%s", result_json);

    nim_loop_post(handle_card_change, ev);
}

/* ------------------------------------------------------------------ */
/*  Get name card callback                                             */
/* ------------------------------------------------------------------ */

typedef enum {
    kCardStepGetMyLocal = 0,
    kCardStepGetMyOnline = 1,
    kCardStepGetAssistOnline = 2,
} card_step_t;

typedef struct {
    char result_json[8192];
    card_step_t step;
} get_card_event_t;

/**
 * 主线程处理获取名片结果
 */
static void handle_get_card_result(void* data) {
    get_card_event_t* ev = (get_card_event_t*)data;

    const char* step_label = "unknown";
    switch (ev->step) {
        case kCardStepGetMyLocal:
            step_label = "get-card-local";
            break;
        case kCardStepGetMyOnline:
            step_label = "get-card-online";
            break;
        case kCardStepGetAssistOnline:
            step_label = "get-assist-online";
            break;
    }

    printf("\n[%s] result received\n", step_label);

    if (ev->result_json[0] != '\0') {
        cJSON* root = cJSON_Parse(ev->result_json);
        if (root && cJSON_IsArray(root)) {
            int count = cJSON_GetArraySize(root);
            if (count > 0) {
                for (int i = 0; i < count; i++) {
                    cJSON* card = cJSON_GetArrayItem(root, i);
                    print_name_card(card, step_label);
                }
            } else {
                printf("[%s] no name cards found\n", step_label);
            }
            cJSON_Delete(root);
        } else {
            printf("[%s] no name cards found\n", step_label);
            if (root)
                cJSON_Delete(root);
        }
    } else {
        printf("[%s] no name cards found\n", step_label);
    }

    /* 根据步骤决定下一步 */
    switch (ev->step) {
        case kCardStepGetMyLocal:
            nim_loop_post_delayed(do_update_my_card, NULL, 500);
            break;
        case kCardStepGetMyOnline:
            nim_loop_post_delayed(do_get_assist_card_online, NULL, 500);
            break;
        case kCardStepGetAssistOnline:
            printf("\n[done] all operations completed successfully!\n");
            nim_sample_set_result(0);
            nim_sample_logout_and_exit(NULL);
            break;
    }

    free(ev);
}

/**
 * SDK 获取名片回调（后台线程）— 用于 get local / get online
 * user_data 传入 card_step_t 指针
 */
static void on_get_card_callback(const char* result_json, const char* json_extension, const void* user_data) {
    (void)json_extension;

    get_card_event_t* ev = (get_card_event_t*)calloc(1, sizeof(get_card_event_t));
    if (!ev)
        return;

    if (user_data)
        ev->step = *(const card_step_t*)user_data;

    if (result_json)
        snprintf(ev->result_json, sizeof(ev->result_json), "%s", result_json);

    nim_loop_post(handle_get_card_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Update name card callback                                          */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
} update_card_event_t;

/**
 * 主线程处理更新名片结果
 */
static void handle_update_card_result(void* data) {
    update_card_event_t* ev = (update_card_event_t*)data;

    printf("\n[update-card] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->res_code == kNIMResSuccess) {
        printf("[update-card] name card updated successfully!\n");
        nim_loop_post_delayed(do_get_my_card_online, NULL, 500);
    } else {
        fprintf(stderr, "[update-card] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 更新名片回调（后台线程）
 */
static void on_update_card_callback(int res_code, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    update_card_event_t* ev = (update_card_event_t*)calloc(1, sizeof(update_card_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    nim_loop_post(handle_update_card_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static card_step_t g_step_local = kCardStepGetMyLocal;
static card_step_t g_step_my_online = kCardStepGetMyOnline;
static card_step_t g_step_assist_online = kCardStepGetAssistOnline;

static void do_get_my_card_local(void* data) {
    (void)data;
    printf("\n[get-card-local] getting local name card for '%s' ...\n", g_my_account);

    char* accids_json = build_accids_json(g_my_account);
    if (!accids_json) {
        fprintf(stderr, "[get-card-local] failed to build accids JSON\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    nim_user_get_user_name_card(accids_json, "", on_get_card_callback, &g_step_local);
    free(accids_json);
}

static void do_update_my_card(void* data) {
    (void)data;
    printf("\n[update-card] updating name card: nickname='%s' ...\n", g_nickname);

    cJSON* info = cJSON_CreateObject();
    if (!info) {
        fprintf(stderr, "[update-card] failed to create JSON\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    cJSON_AddStringToObject(info, kNIMNameCardKeyAccid, g_my_account);
    cJSON_AddStringToObject(info, kNIMNameCardKeyName, g_nickname);
    cJSON_AddStringToObject(info, kNIMNameCardKeySign, "Updated by NIM SDK sample");

    char* info_str = cJSON_PrintUnformatted(info);
    cJSON_Delete(info);

    if (!info_str) {
        fprintf(stderr, "[update-card] failed to print JSON\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    nim_user_update_my_user_name_card(info_str, "", on_update_card_callback, NULL);
    free(info_str);
}

static void do_get_my_card_online(void* data) {
    (void)data;
    printf("\n[get-card-online] getting online name card for '%s' (verify update) ...\n", g_my_account);

    char* accids_json = build_accids_json(g_my_account);
    if (!accids_json) {
        fprintf(stderr, "[get-card-online] failed to build accids JSON\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    nim_user_get_user_name_card_online(accids_json, "", on_get_card_callback, &g_step_my_online);
    free(accids_json);
}

static void do_get_assist_card_online(void* data) {
    (void)data;
    printf("\n[get-assist-online] getting online name card for '%s' ...\n", g_assist_account);

    char* accids_json = build_accids_json(g_assist_account);
    if (!accids_json) {
        fprintf(stderr, "[get-assist-online] failed to build accids JSON\n");
        nim_sample_set_result(0);
        nim_sample_logout_and_exit(NULL);
        return;
    }

    nim_user_get_user_name_card_online(accids_json, "", on_get_card_callback, &g_step_assist_online);
    free(accids_json);
}

static void do_register_and_start(void* data) {
    (void)data;
    printf("[init] registering name card change callback ...\n");
    nim_user_reg_user_name_card_changed_cb("", on_card_change_callback, NULL);
    printf("[init] callback registered\n");
    do_get_my_card_local(NULL);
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
        "  --assist-account <ACCOUNT>  Another user's account to query name card\n"
        "  --nickname   <NAME>     Nickname to set (default: \"NIM_Sample_User\")\n"
        "  --env-dir    <DIR>      Directory containing .env / .env.local\n"
        "  --help                  Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  cp .env.example .env.local   # fill in your credentials\n"
        "  ./%s --assist-account TARGET_ACCOUNT --nickname \"My Nickname\"\n",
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
    const char* cli_nickname = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc) {
            cli_assist_account = argv[++i];
        } else if (strcmp(argv[i], "--nickname") == 0 && i + 1 < argc) {
            cli_nickname = argv[++i];
        }
    }

    g_my_account = args.account;
    g_assist_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);
    g_nickname = cli_nickname ? cli_nickname : "NIM_Sample_User";

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_assist_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Name Card Management Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);
    printf("  nickname:   %s\n", g_nickname);

    if (nim_sample_init(&args, "name_card_sample", "name_card_sample_db_key_000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_start, 30000);
}
