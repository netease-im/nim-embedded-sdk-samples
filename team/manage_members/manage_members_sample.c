/**
 * @file manage_members_sample.c
 * @brief NIM SDK 群组成员管理示例
 *
 * 场景描述：
 *   演示群成员管理操作。登录成功后，创建一个普通群组（包含辅助账号），
 *   查询所有群详细信息，邀请辅助账号（演示邀请API），踢出辅助账号，
 *   最后解散群组并登出。
 *
 * 涉及接口：
 *   - nim_team_reg_team_event_cb                注册群通知回调
 *   - nim_team_create_team_async                创建群组
 *   - nim_team_query_all_my_teams_info_async    查询所有群详细信息
 *   - nim_team_invite_async                     邀请成员
 *   - nim_team_kick_async                       踢出成员
 *   - nim_team_dismiss_async                    解散群
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./manage_members_sample --assist-account TARGET_ACCOUNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"
#include "nim_team.h"
#include "nim_team_def.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_assist_account = NULL;
static char g_team_id[128] = {0};

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_create_team(void* data);
static void do_query_all_teams_info(void* data);
static void do_invite_member(void* data);
static void do_kick_member(void* data);
static void do_dismiss_team(void* data);

/* ------------------------------------------------------------------ */
/*  Team event notification callback                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    int notification_id;
    char tid[128];
    char result[4096];
} team_event_t;

static void handle_team_event(void* data) {
    team_event_t* ev = (team_event_t*)data;
    printf("\n[team-event] code=%d(%s)  notify_id=%d  tid=%s\n", ev->res_code, nim_sample_res_code_str(ev->res_code),
        ev->notification_id, ev->tid);
    if (ev->result[0] != '\0') {
        cJSON* root = cJSON_Parse(ev->result);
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

static void on_team_event_cb(int res_code,
    int notification_id,
    const char* tid,
    const char* result,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;
    team_event_t* ev = (team_event_t*)calloc(1, sizeof(team_event_t));
    if (!ev)
        return;
    ev->res_code = res_code;
    ev->notification_id = notification_id;
    if (tid)
        snprintf(ev->tid, sizeof(ev->tid), "%s", tid);
    if (result)
        snprintf(ev->result, sizeof(ev->result), "%s", result);
    nim_loop_post(handle_team_event, ev);
}

/* ------------------------------------------------------------------ */
/*  Generic team opt callback                                          */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    char tid[128];
    char label[64];
    void (*next_action)(void* data);
} team_opt_event_t;

static void handle_team_opt_result(void* data) {
    team_opt_event_t* ev = (team_opt_event_t*)data;
    printf("\n[%s] result: code=%d (%s)  tid=%s\n", ev->label, ev->res_code, nim_sample_res_code_str(ev->res_code),
        ev->tid);

    if (ev->next_action)
        nim_loop_post_delayed(ev->next_action, NULL, 500);

    free(ev);
}

/* Helper: create a team_opt callback that chains to next_action */
typedef struct {
    char label[64];
    void (*next_action)(void* data);
} opt_cb_ctx_t;

static void on_team_opt_cb(int res_code,
    int notification_id,
    const char* tid,
    const char* result,
    const char* json_extension,
    const void* user_data) {
    (void)notification_id;
    (void)result;
    (void)json_extension;

    opt_cb_ctx_t* ctx = (opt_cb_ctx_t*)user_data;
    team_opt_event_t* ev = (team_opt_event_t*)calloc(1, sizeof(team_opt_event_t));
    if (!ev) {
        free(ctx);
        return;
    }
    ev->res_code = res_code;
    if (tid)
        snprintf(ev->tid, sizeof(ev->tid), "%s", tid);
    if (ctx) {
        snprintf(ev->label, sizeof(ev->label), "%s", ctx->label);
        ev->next_action = ctx->next_action;
        free(ctx);
    }
    nim_loop_post(handle_team_opt_result, ev);
}

static opt_cb_ctx_t* make_opt_ctx(const char* label, void (*next)(void*)) {
    opt_cb_ctx_t* ctx = (opt_cb_ctx_t*)calloc(1, sizeof(opt_cb_ctx_t));
    if (ctx) {
        snprintf(ctx->label, sizeof(ctx->label), "%s", label);
        ctx->next_action = next;
    }
    return ctx;
}

/* ------------------------------------------------------------------ */
/*  Create team callback (special: captures tid)                       */
/* ------------------------------------------------------------------ */

static void handle_create_result(void* data) {
    team_opt_event_t* ev = (team_opt_event_t*)data;
    printf("\n[create] result: code=%d (%s)  tid=%s\n", ev->res_code, nim_sample_res_code_str(ev->res_code), ev->tid);

    if (ev->res_code == kNIMResSuccess || ev->res_code == 810) {
        printf("[create] team created successfully!\n");
        snprintf(g_team_id, sizeof(g_team_id), "%s", ev->tid);
        nim_loop_post_delayed(do_query_all_teams_info, NULL, 1000);
    } else {
        fprintf(stderr, "[create] failed: code=%d\n", ev->res_code);
        nim_sample_logout_and_exit(NULL);
    }
    free(ev);
}

static void on_create_cb(int res_code,
    int notification_id,
    const char* tid,
    const char* result,
    const char* json_extension,
    const void* user_data) {
    (void)notification_id;
    (void)result;
    (void)json_extension;
    (void)user_data;
    team_opt_event_t* ev = (team_opt_event_t*)calloc(1, sizeof(team_opt_event_t));
    if (!ev)
        return;
    ev->res_code = res_code;
    if (tid)
        snprintf(ev->tid, sizeof(ev->tid), "%s", tid);
    nim_loop_post(handle_create_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Query all my teams info callback                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    int team_count;
    char result[8192];
} teams_info_event_t;

static void handle_teams_info_result(void* data) {
    teams_info_event_t* ev = (teams_info_event_t*)data;
    printf("\n[teams-info] team count: %d\n", ev->team_count);

    if (ev->result[0] != '\0') {
        cJSON* arr = cJSON_Parse(ev->result);
        if (arr && cJSON_IsArray(arr)) {
            int n = cJSON_GetArraySize(arr);
            for (int i = 0; i < n; i++) {
                cJSON* t = cJSON_GetArrayItem(arr, i);
                if (!t)
                    continue;
                char tid_buf[32] = "";
                const char* name = "";
                int type = 0;
                int mc = 0;
                cJSON* f = cJSON_GetObjectItemCaseSensitive(t, kNIMTeamInfoKeyID);
                if (cJSON_IsString(f) && f->valuestring)
                    snprintf(tid_buf, sizeof(tid_buf), "%s", f->valuestring);
                else if (cJSON_IsNumber(f))
                    snprintf(tid_buf, sizeof(tid_buf), "%.0f", f->valuedouble);
                f = cJSON_GetObjectItemCaseSensitive(t, kNIMTeamInfoKeyName);
                if (cJSON_IsString(f) && f->valuestring)
                    name = f->valuestring;
                f = cJSON_GetObjectItemCaseSensitive(t, kNIMTeamInfoKeyType);
                if (cJSON_IsNumber(f))
                    type = f->valueint;
                f = cJSON_GetObjectItemCaseSensitive(t, kNIMTeamInfoKeyMemberCount);
                if (cJSON_IsNumber(f))
                    mc = f->valueint;
                printf("  [%d] tid=%s  name=%s  type=%d  members=%d\n", i, tid_buf, name, type, mc);
            }
        }
        if (arr)
            cJSON_Delete(arr);
    }

    nim_loop_post_delayed(do_invite_member, NULL, 500);
    free(ev);
}

static void on_teams_info_cb(int team_count, const char* result, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;
    teams_info_event_t* ev = (teams_info_event_t*)calloc(1, sizeof(teams_info_event_t));
    if (!ev)
        return;
    ev->team_count = team_count;
    if (result)
        snprintf(ev->result, sizeof(ev->result), "%s", result);
    nim_loop_post(handle_teams_info_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Dismiss team callback (final step)                                 */
/* ------------------------------------------------------------------ */

static void handle_dismiss_result(void* data) {
    team_opt_event_t* ev = (team_opt_event_t*)data;
    printf("\n[dismiss] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
    if (ev->res_code == kNIMResSuccess)
        printf("[dismiss] team dismissed successfully!\n");
    nim_sample_set_result(0);
    nim_sample_logout_and_exit(NULL);
    free(ev);
}

static void on_dismiss_cb(int res_code,
    int notification_id,
    const char* tid,
    const char* result,
    const char* json_extension,
    const void* user_data) {
    (void)notification_id;
    (void)tid;
    (void)result;
    (void)json_extension;
    (void)user_data;
    team_opt_event_t* ev = (team_opt_event_t*)calloc(1, sizeof(team_opt_event_t));
    if (!ev)
        return;
    ev->res_code = res_code;
    nim_loop_post(handle_dismiss_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_create_team(void* data) {
    (void)data;
    printf("\n[create] creating normal team with '%s' ...\n", g_assist_account);

    cJSON* info = cJSON_CreateObject();
    cJSON_AddStringToObject(info, kNIMTeamInfoKeyName, "Member Mgmt Team");
    cJSON_AddNumberToObject(info, kNIMTeamInfoKeyType, kNIMTeamTypeNormal);
    char* info_str = cJSON_PrintUnformatted(info);
    cJSON_Delete(info);

    cJSON* uids = cJSON_CreateArray();
    cJSON_AddItemToArray(uids, cJSON_CreateString(g_assist_account));
    char* uids_str = cJSON_PrintUnformatted(uids);
    cJSON_Delete(uids);

    nim_team_create_team_async(info_str, uids_str, "Join us!", "", on_create_cb, NULL);
    free(info_str);
    free(uids_str);
}

static void do_query_all_teams_info(void* data) {
    (void)data;
    printf("\n[teams-info] querying all my teams info ...\n");
    nim_team_query_all_my_teams_info_async("", on_teams_info_cb, NULL);
}

static void do_invite_member(void* data) {
    (void)data;
    printf("\n[invite] inviting '%s' to team '%s' ...\n", g_assist_account, g_team_id);

    cJSON* uids = cJSON_CreateArray();
    cJSON_AddItemToArray(uids, cJSON_CreateString(g_assist_account));
    char* uids_str = cJSON_PrintUnformatted(uids);
    cJSON_Delete(uids);

    nim_team_invite_async(
        g_team_id, uids_str, "Please join!", "", on_team_opt_cb, make_opt_ctx("invite", do_kick_member));
    free(uids_str);
}

static void do_kick_member(void* data) {
    (void)data;
    printf("\n[kick] kicking '%s' from team '%s' ...\n", g_assist_account, g_team_id);

    cJSON* uids = cJSON_CreateArray();
    cJSON_AddItemToArray(uids, cJSON_CreateString(g_assist_account));
    char* uids_str = cJSON_PrintUnformatted(uids);
    cJSON_Delete(uids);

    nim_team_kick_async(g_team_id, uids_str, "", on_team_opt_cb, make_opt_ctx("kick", do_dismiss_team));
    free(uids_str);
}

static void do_dismiss_team(void* data) {
    (void)data;
    printf("\n[dismiss] dismissing team '%s' ...\n", g_team_id);
    nim_team_dismiss_async(g_team_id, "", on_dismiss_cb, NULL);
}

static void do_register_and_create(void* data) {
    (void)data;
    printf("[init] registering team event callback ...\n");
    nim_team_reg_team_event_cb("", on_team_event_cb, NULL);
    printf("[init] callback registered\n");
    do_create_team(NULL);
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
        "  --assist-account <ACCOUNT>  Account to invite/kick\n"
        "  --env-dir    <DIR>      Directory containing .env / .env.local\n"
        "  --help                  Show this message\n",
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

    const char* cli_assist = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--assist-account") == 0 && i + 1 < argc)
            cli_assist = argv[++i];
    }
    g_assist_account = cli_assist ? cli_assist : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_assist_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Manage Members Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);

    if (nim_sample_init(&args, "manage_members_sample", "manage_members_db_key_000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_create, 30000);
}
