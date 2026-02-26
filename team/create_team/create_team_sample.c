/**
 * @file create_team_sample.c
 * @brief NIM SDK 创建/查询/更新/解散群组示例
 *
 * 场景描述：
 *   演示群组生命周期管理。登录成功后，创建一个普通群组（包含辅助账号），
 *   查询群信息并打印，更新群名称，查询群成员列表，查询我的所有群，
 *   最后解散群组并登出。
 *
 * 涉及接口：
 *   - nim_team_reg_team_event_cb          注册群通知回调
 *   - nim_team_create_team_async          创建群组
 *   - nim_team_query_team_info_async      查询群信息
 *   - nim_team_update_team_info_async     更新群信息
 *   - nim_team_query_team_members_async   查询群成员
 *   - nim_team_query_all_my_teams_async   查询我的所有群
 *   - nim_team_dismiss_async              解散群
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./create_team_sample --assist-account TARGET_ACCOUNT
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
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static const char* team_type_str(int type) {
    switch (type) {
        case kNIMTeamTypeNormal:
            return "normal";
        case kNIMTeamTypeAdvanced:
            return "advanced";
        default:
            return "unknown";
    }
}

static const char* team_user_type_str(int type) {
    switch (type) {
        case kNIMTeamUserTypeNomal:
            return "normal";
        case kNIMTeamUserTypeCreator:
            return "creator";
        case kNIMTeamUserTypeManager:
            return "manager";
        case kNIMTeamUserTypeApply:
            return "apply";
        default:
            return "unknown";
    }
}

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_create_team(void* data);
static void do_query_team_info(void* data);
static void do_update_team_name(void* data);
static void do_query_members(void* data);
static void do_query_my_teams(void* data);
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
/*  Create team callback                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    char tid[128];
} team_opt_event_t;

static void handle_create_result(void* data) {
    team_opt_event_t* ev = (team_opt_event_t*)data;
    printf("\n[create] result: code=%d (%s)  tid=%s\n", ev->res_code, nim_sample_res_code_str(ev->res_code), ev->tid);

    if (ev->res_code == kNIMResSuccess || ev->res_code == 810) {
        printf("[create] team created successfully!\n");
        snprintf(g_team_id, sizeof(g_team_id), "%s", ev->tid);
        nim_loop_post_delayed(do_query_team_info, NULL, 1000);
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
/*  Query team info callback                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    char tid[128];
    char name[256];
    int type;
    char creator[256];
    int member_count;
    char intro[512];
} team_info_event_t;

static void handle_query_info_result(void* data) {
    team_info_event_t* ev = (team_info_event_t*)data;
    printf("\n[query-info] team info:\n");
    printf("  tid:          %s\n", ev->tid);
    printf("  name:         %s\n", ev->name);
    printf("  type:         %s(%d)\n", team_type_str(ev->type), ev->type);
    printf("  creator:      %s\n", ev->creator);
    printf("  member_count: %d\n", ev->member_count);
    printf("  intro:        %s\n", ev->intro[0] != '\0' ? ev->intro : "(none)");

    nim_loop_post_delayed(do_update_team_name, NULL, 500);
    free(ev);
}

static void on_query_info_cb(const char* tid, const char* result, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;
    team_info_event_t* ev = (team_info_event_t*)calloc(1, sizeof(team_info_event_t));
    if (!ev)
        return;
    if (tid)
        snprintf(ev->tid, sizeof(ev->tid), "%s", tid);
    if (result) {
        cJSON* root = cJSON_Parse(result);
        if (root) {
            cJSON* item = cJSON_GetObjectItemCaseSensitive(root, kNIMTeamInfoKeyName);
            if (cJSON_IsString(item) && item->valuestring)
                snprintf(ev->name, sizeof(ev->name), "%s", item->valuestring);
            item = cJSON_GetObjectItemCaseSensitive(root, kNIMTeamInfoKeyType);
            if (cJSON_IsNumber(item))
                ev->type = item->valueint;
            item = cJSON_GetObjectItemCaseSensitive(root, kNIMTeamInfoKeyCreator);
            if (cJSON_IsString(item) && item->valuestring)
                snprintf(ev->creator, sizeof(ev->creator), "%s", item->valuestring);
            item = cJSON_GetObjectItemCaseSensitive(root, kNIMTeamInfoKeyMemberCount);
            if (cJSON_IsNumber(item))
                ev->member_count = item->valueint;
            item = cJSON_GetObjectItemCaseSensitive(root, kNIMTeamInfoKeyIntro);
            if (cJSON_IsString(item) && item->valuestring)
                snprintf(ev->intro, sizeof(ev->intro), "%s", item->valuestring);
            cJSON_Delete(root);
        }
    }
    nim_loop_post(handle_query_info_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Update team info callback                                          */
/* ------------------------------------------------------------------ */

static void handle_update_result(void* data) {
    team_opt_event_t* ev = (team_opt_event_t*)data;
    printf("\n[update] result: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
    nim_loop_post_delayed(do_query_members, NULL, 500);
    free(ev);
}

static void on_update_cb(int res_code,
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
    nim_loop_post(handle_update_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Query team members callback                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    char tid[128];
    int member_count;
    char result[8192];
} team_members_event_t;

static void handle_query_members_result(void* data) {
    team_members_event_t* ev = (team_members_event_t*)data;
    printf("\n[members] tid=%s  count=%d\n", ev->tid, ev->member_count);
    if (ev->result[0] != '\0') {
        cJSON* arr = cJSON_Parse(ev->result);
        if (arr && cJSON_IsArray(arr)) {
            int n = cJSON_GetArraySize(arr);
            for (int i = 0; i < n; i++) {
                cJSON* m = cJSON_GetArrayItem(arr, i);
                if (!m)
                    continue;
                const char* accid = "";
                int utype = 0;
                const char* nick = "";
                cJSON* f = cJSON_GetObjectItemCaseSensitive(m, kNIMTeamUserKeyAccID);
                if (cJSON_IsString(f) && f->valuestring)
                    accid = f->valuestring;
                f = cJSON_GetObjectItemCaseSensitive(m, kNIMTeamUserKeyType);
                if (cJSON_IsNumber(f))
                    utype = f->valueint;
                f = cJSON_GetObjectItemCaseSensitive(m, kNIMTeamUserKeyNick);
                if (cJSON_IsString(f) && f->valuestring)
                    nick = f->valuestring;
                printf("  [%d] accid=%s  type=%s(%d)  nick=%s\n", i, accid, team_user_type_str(utype), utype,
                    nick[0] != '\0' ? nick : "(none)");
            }
        }
        if (arr)
            cJSON_Delete(arr);
    }
    nim_loop_post_delayed(do_query_my_teams, NULL, 500);
    free(ev);
}

static void on_query_members_cb(const char* tid,
    int member_count,
    bool include_user_info,
    const char* result,
    const char* json_extension,
    const void* user_data) {
    (void)include_user_info;
    (void)json_extension;
    (void)user_data;
    team_members_event_t* ev = (team_members_event_t*)calloc(1, sizeof(team_members_event_t));
    if (!ev)
        return;
    if (tid)
        snprintf(ev->tid, sizeof(ev->tid), "%s", tid);
    ev->member_count = member_count;
    if (result)
        snprintf(ev->result, sizeof(ev->result), "%s", result);
    nim_loop_post(handle_query_members_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Query all my teams callback                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    int team_count;
    char result[4096];
} my_teams_event_t;

static void handle_my_teams_result(void* data) {
    my_teams_event_t* ev = (my_teams_event_t*)data;
    printf("\n[my-teams] count=%d\n", ev->team_count);
    if (ev->result[0] != '\0') {
        cJSON* arr = cJSON_Parse(ev->result);
        if (arr && cJSON_IsArray(arr)) {
            int n = cJSON_GetArraySize(arr);
            for (int i = 0; i < n; i++) {
                cJSON* item = cJSON_GetArrayItem(arr, i);
                if (cJSON_IsString(item) && item->valuestring)
                    printf("  [%d] tid=%s\n", i, item->valuestring);
            }
        }
        if (arr)
            cJSON_Delete(arr);
    }
    nim_loop_post_delayed(do_dismiss_team, NULL, 500);
    free(ev);
}

static void on_my_teams_cb(int team_count, const char* result, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;
    my_teams_event_t* ev = (my_teams_event_t*)calloc(1, sizeof(my_teams_event_t));
    if (!ev)
        return;
    ev->team_count = team_count;
    if (result)
        snprintf(ev->result, sizeof(ev->result), "%s", result);
    nim_loop_post(handle_my_teams_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Dismiss team callback                                              */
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

    /* 构造群信息 JSON */
    cJSON* info = cJSON_CreateObject();
    cJSON_AddStringToObject(info, kNIMTeamInfoKeyName, "SDK Sample Team");
    cJSON_AddNumberToObject(info, kNIMTeamInfoKeyType, kNIMTeamTypeNormal);
    cJSON_AddStringToObject(info, kNIMTeamInfoKeyIntro, "Created by NIM SDK sample");
    char* info_str = cJSON_PrintUnformatted(info);
    cJSON_Delete(info);

    /* 构造成员 JSON array */
    cJSON* uids = cJSON_CreateArray();
    cJSON_AddItemToArray(uids, cJSON_CreateString(g_assist_account));
    char* uids_str = cJSON_PrintUnformatted(uids);
    cJSON_Delete(uids);

    nim_team_create_team_async(info_str, uids_str, "Welcome to our team!", "", on_create_cb, NULL);
    free(info_str);
    free(uids_str);
}

static void do_query_team_info(void* data) {
    (void)data;
    printf("\n[query-info] querying team info for '%s' ...\n", g_team_id);
    nim_team_query_team_info_async(g_team_id, "", on_query_info_cb, NULL);
}

static void do_update_team_name(void* data) {
    (void)data;
    printf("\n[update] updating team name to 'Updated Sample Team' ...\n");

    cJSON* info = cJSON_CreateObject();
    cJSON_AddStringToObject(info, kNIMTeamInfoKeyID, g_team_id);
    cJSON_AddStringToObject(info, kNIMTeamInfoKeyName, "Updated Sample Team");
    char* info_str = cJSON_PrintUnformatted(info);
    cJSON_Delete(info);

    nim_team_update_team_info_async(g_team_id, info_str, "", on_update_cb, NULL);
    free(info_str);
}

static void do_query_members(void* data) {
    (void)data;
    printf("\n[members] querying members for '%s' ...\n", g_team_id);
    nim_team_query_team_members_async(g_team_id, true, "", on_query_members_cb, NULL);
}

static void do_query_my_teams(void* data) {
    (void)data;
    printf("\n[my-teams] querying all my teams ...\n");
    nim_team_query_all_my_teams_async("", on_my_teams_cb, NULL);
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
        "  --assist-account <ACCOUNT>  Account to invite into the team\n"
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

    printf("NIM SDK Create Team Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);

    if (nim_sample_init(&args, "create_team_sample", "create_team_sample_db_key_0") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_create, 30000);
}
