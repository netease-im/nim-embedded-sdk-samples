/**
 * @file query_sessions_sample.c
 * @brief NIM SDK 最近会话列表示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 管理最近会话列表。
 *   登录成功后，注册会话变更通知回调，查询所有最近会话并打印，
 *   获取未读消息总数，然后对指定会话清零未读数、删除该会话，
 *   最后删除所有会话，登出并清理 SDK。
 *
 * 涉及接口：
 *   - nim_client_init                            初始化 SDK
 *   - nim_client_login                           登录
 *   - nim_session_reg_change_cb                  注册会话变更通知回调
 *   - nim_session_query_all_recent_session_async  查询所有最近会话
 *   - nim_session_get_all_unread_count           获取未读消息总数（同步）
 *   - nim_session_set_unread_count_zero_async    清零指定会话未读数
 *   - nim_session_delete_recent_session_async    删除指定会话
 *   - nim_session_delete_all_recent_session_async 删除所有会话
 *   - nim_client_logout                          登出
 *   - nim_client_cleanup                         清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./query_sessions_sample --assist-account TARGET_ACCOUNT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"
#include "nim_session.h"
#include "nim_session_def.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_assist_account = NULL;

/**
 * 步骤计数器：防止回调和超时重复触发下一步。
 * 每个 handler 检查当前 step，只有匹配时才执行。
 */
static int g_step = 0;
enum { STEP_CLEAR = 0, STEP_DELETE = 1, STEP_DELETE_ALL = 2, STEP_DONE = 3 };

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static const char* session_type_str(int type) {
    switch (type) {
        case kNIMSessionTypeP2P:
            return "P2P";
        case kNIMSessionTypeTeam:
            return "Team";
        default:
            return "unknown";
    }
}

static const char* session_command_str(int cmd) {
    switch (cmd) {
        case kNIMSessionCommandAdd:
            return "add";
        case kNIMSessionCommandRemove:
            return "remove";
        case kNIMSessionCommandRemoveAll:
            return "remove_all";
        case kNIMSessionCommandRemoveAllP2P:
            return "remove_all_p2p";
        case kNIMSessionCommandRemoveAllTeam:
            return "remove_all_team";
        case kNIMSessionCommandMsgDeleted:
            return "msg_deleted";
        case kNIMSessionCommandAllMsgDeleted:
            return "all_msg_deleted";
        case kNIMSessionCommandAllP2PMsgDeleted:
            return "all_p2p_msg_deleted";
        case kNIMSessionCommandAllTeamMsgDeleted:
            return "all_team_msg_deleted";
        case kNIMSessionCommandUpdate:
            return "update";
        default:
            return "unknown";
    }
}

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_query_sessions(void* data);
static void do_get_unread_count(void* data);
static void do_clear_unread(void* data);
static void do_delete_session(void* data);
static void do_delete_all_sessions(void* data);

/* ------------------------------------------------------------------ */
/*  Session change notification callback                               */
/* ------------------------------------------------------------------ */

typedef struct {
    int rescode;
    int total_unread;
    int command;
    char session_id[256];
    int session_type;
} session_change_event_t;

/**
 * 主线程处理会话变更通知
 */
static void handle_session_change(void* data) {
    session_change_event_t* ev = (session_change_event_t*)data;

    printf("\n[session-change] code=%d(%s)  total_unread=%d  command=%s(%d)  session=%s  type=%s(%d)\n", ev->rescode,
        nim_sample_res_code_str(ev->rescode), ev->total_unread, session_command_str(ev->command), ev->command,
        ev->session_id[0] != '\0' ? ev->session_id : "(none)", session_type_str(ev->session_type), ev->session_type);

    free(ev);
}

/**
 * SDK 会话变更通知回调（后台线程）
 *
 * result JSON 结构：
 * {
 *   "id": "account_or_tid",
 *   "type": 0,             // NIMSessionType
 *   "command": 0,          // NIMSessionCommand
 *   "unread_count": 0,
 *   ...
 * }
 */
static void on_session_change_callback(int rescode,
    const char* result,
    int total_unread_counts,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    session_change_event_t* ev = (session_change_event_t*)calloc(1, sizeof(session_change_event_t));
    if (!ev)
        return;

    ev->rescode = rescode;
    ev->total_unread = total_unread_counts;

    if (result) {
        cJSON* root = cJSON_Parse(result);
        if (root) {
            cJSON* item = cJSON_GetObjectItemCaseSensitive(root, kNIMSessionId);
            if (cJSON_IsString(item) && item->valuestring)
                snprintf(ev->session_id, sizeof(ev->session_id), "%s", item->valuestring);

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMSessionType);
            if (cJSON_IsNumber(item))
                ev->session_type = item->valueint;

            item = cJSON_GetObjectItemCaseSensitive(root, kNIMSessionCommand);
            if (cJSON_IsNumber(item))
                ev->command = item->valueint;

            cJSON_Delete(root);
        }
    }

    nim_loop_post(handle_session_change, ev);
}

/* ------------------------------------------------------------------ */
/*  Query sessions callback                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    int total_unread;
    char result_json[16384];
} query_sessions_event_t;

/**
 * 主线程处理查询会话列表结果
 */
static void handle_query_sessions_result(void* data) {
    query_sessions_event_t* ev = (query_sessions_event_t*)data;

    printf("\n[query] total unread: %d\n", ev->total_unread);

    if (ev->result_json[0] != '\0') {
        cJSON* root = cJSON_Parse(ev->result_json);
        if (root) {
            cJSON* count_item = cJSON_GetObjectItemCaseSensitive(root, kNIMSessionListCount);
            int count = cJSON_IsNumber(count_item) ? count_item->valueint : 0;
            printf("[query] session count: %d\n", count);

            cJSON* content = cJSON_GetObjectItemCaseSensitive(root, kNIMSessionListContent);
            if (cJSON_IsArray(content)) {
                int arr_size = cJSON_GetArraySize(content);
                for (int i = 0; i < arr_size; i++) {
                    cJSON* session = cJSON_GetArrayItem(content, i);
                    if (!session)
                        continue;

                    const char* sid = "";
                    int stype = 0;
                    int unread = 0;
                    const char* body = "";
                    long long msg_time = 0;

                    cJSON* field = cJSON_GetObjectItemCaseSensitive(session, kNIMSessionId);
                    if (cJSON_IsString(field) && field->valuestring)
                        sid = field->valuestring;

                    field = cJSON_GetObjectItemCaseSensitive(session, kNIMSessionType);
                    if (cJSON_IsNumber(field))
                        stype = field->valueint;

                    field = cJSON_GetObjectItemCaseSensitive(session, kNIMSessionUnreadCount);
                    if (cJSON_IsNumber(field))
                        unread = field->valueint;

                    field = cJSON_GetObjectItemCaseSensitive(session, kNIMSessionMsgBody);
                    if (cJSON_IsString(field) && field->valuestring)
                        body = field->valuestring;

                    field = cJSON_GetObjectItemCaseSensitive(session, kNIMSessionMsgTime);
                    if (cJSON_IsNumber(field))
                        msg_time = (long long)field->valuedouble;

                    printf("  [%d] id=%s  type=%s(%d)  unread=%d  body=\"%s\"  time=%lld\n", i, sid,
                        session_type_str(stype), stype, unread, body, msg_time);
                }
            }
            cJSON_Delete(root);
        }
    } else {
        printf("[query] no sessions found\n");
    }

    /* 查询完成后获取未读总数 */
    nim_loop_post_delayed(do_get_unread_count, NULL, 500);

    free(ev);
}

/**
 * SDK 查询会话列表回调（后台线程）
 */
static void on_query_sessions_callback(int total_unread_count,
    const char* result,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    query_sessions_event_t* ev = (query_sessions_event_t*)calloc(1, sizeof(query_sessions_event_t));
    if (!ev)
        return;

    ev->total_unread = total_unread_count;
    if (result)
        snprintf(ev->result_json, sizeof(ev->result_json), "%s", result);

    nim_loop_post(handle_query_sessions_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Session operation callbacks                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    int rescode;
    int total_unread;
} session_op_event_t;

static session_op_event_t* parse_session_op(int rescode, int total_unread_counts) {
    session_op_event_t* ev = (session_op_event_t*)calloc(1, sizeof(session_op_event_t));
    if (!ev)
        return NULL;
    ev->rescode = rescode;
    ev->total_unread = total_unread_counts;
    return ev;
}

/**
 * 清零未读数完成后 → 删除指定会话
 */
static void handle_clear_unread_result(void* data) {
    session_op_event_t* ev = (session_op_event_t*)data;
    if (g_step != STEP_CLEAR) {
        free(ev);
        return;
    }
    g_step = STEP_DELETE;
    printf("\n[clear-unread] result: code=%d (%s)  total_unread=%d\n", ev->rescode,
        nim_sample_res_code_str(ev->rescode), ev->total_unread);
    nim_loop_post_delayed(do_delete_session, NULL, 500);
    free(ev);
}

static void on_clear_unread_cb(int rescode,
    const char* result,
    int total_unread_counts,
    const char* json_extension,
    const void* user_data) {
    (void)result;
    (void)json_extension;
    (void)user_data;
    session_op_event_t* ev = parse_session_op(rescode, total_unread_counts);
    if (ev)
        nim_loop_post(handle_clear_unread_result, ev);
}

/**
 * 删除指定会话完成后 → 删除所有会话
 */
static void handle_delete_session_result(void* data) {
    session_op_event_t* ev = (session_op_event_t*)data;
    if (g_step != STEP_DELETE) {
        free(ev);
        return;
    }
    g_step = STEP_DELETE_ALL;
    printf("\n[delete-session] result: code=%d (%s)  total_unread=%d\n", ev->rescode,
        nim_sample_res_code_str(ev->rescode), ev->total_unread);
    nim_loop_post_delayed(do_delete_all_sessions, NULL, 500);
    free(ev);
}

static void on_delete_session_cb(int rescode,
    const char* result,
    int total_unread_counts,
    const char* json_extension,
    const void* user_data) {
    (void)result;
    (void)json_extension;
    (void)user_data;
    session_op_event_t* ev = parse_session_op(rescode, total_unread_counts);
    if (ev)
        nim_loop_post(handle_delete_session_result, ev);
}

/**
 * 删除所有会话完成后 → 登出退出
 */
static void handle_delete_all_result(void* data) {
    session_op_event_t* ev = (session_op_event_t*)data;
    if (g_step != STEP_DELETE_ALL) {
        free(ev);
        return;
    }
    g_step = STEP_DONE;
    printf("\n[delete-all] result: code=%d (%s)  total_unread=%d\n", ev->rescode, nim_sample_res_code_str(ev->rescode),
        ev->total_unread);
    nim_sample_set_result(0);
    nim_sample_logout_and_exit(NULL);
    free(ev);
}

static void on_delete_all_cb(int rescode,
    const char* result,
    int total_unread_counts,
    const char* json_extension,
    const void* user_data) {
    (void)result;
    (void)json_extension;
    (void)user_data;
    session_op_event_t* ev = parse_session_op(rescode, total_unread_counts);
    if (ev)
        nim_loop_post(handle_delete_all_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_query_sessions(void* data) {
    (void)data;
    printf("\n[query] querying all recent sessions ...\n");
    nim_session_query_all_recent_session_async("", on_query_sessions_callback, NULL);
}

static void do_get_unread_count(void* data) {
    (void)data;

    uint32_t total = nim_session_get_all_unread_count("");
    printf("\n[unread] total unread count (sync): %u\n", total);

    /* 获取未读总数后清零指定会话 */
    nim_loop_post_delayed(do_clear_unread, NULL, 500);
}

static void do_clear_unread(void* data) {
    (void)data;
    if (g_step != STEP_CLEAR)
        return; /* already advanced by callback */
    printf("\n[clear-unread] clearing unread count for P2P session '%s' ...\n", g_assist_account);
    nim_session_set_unread_count_zero_async(kNIMSessionTypeP2P, g_assist_account, "", on_clear_unread_cb, NULL);
    /* 回调可能不触发（会话不存在时），2秒后自动继续 */
    nim_loop_post_delayed(do_delete_session, NULL, 2000);
}

static void do_delete_session(void* data) {
    (void)data;
    if (g_step > STEP_DELETE)
        return; /* already advanced by callback */
    if (g_step < STEP_DELETE) {
        /* 超时触发，跳过未完成的步骤 */
        g_step = STEP_DELETE;
        printf("\n[clear-unread] skipped (no session or timeout)\n");
    }
    printf("\n[delete-session] deleting P2P session '%s' ...\n", g_assist_account);
    nim_session_delete_recent_session_async(kNIMSessionTypeP2P, g_assist_account, "", on_delete_session_cb, NULL);
    /* 回调可能不触发（会话不存在时），2秒后自动继续 */
    nim_loop_post_delayed(do_delete_all_sessions, NULL, 2000);
}

static void do_delete_all_sessions(void* data) {
    (void)data;
    if (g_step > STEP_DELETE_ALL)
        return; /* already advanced */
    if (g_step < STEP_DELETE_ALL) {
        g_step = STEP_DELETE_ALL;
        printf("\n[delete-session] skipped (no session or timeout)\n");
    }
    printf("\n[delete-all] deleting all recent sessions ...\n");
    nim_session_delete_all_recent_session_async("", on_delete_all_cb, NULL);
    /* 保底超时：如果 delete-all 也不回调，直接退出 */
    nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 3000);
}

static void do_register_and_query(void* data) {
    (void)data;

    /* 注册会话变更回调 */
    printf("[init] registering session change callback ...\n");
    nim_session_reg_change_cb("", on_session_change_callback, NULL);
    printf("[init] callback registered\n");

    do_query_sessions(NULL);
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
        "  --assist-account <ACCOUNT>  Target P2P session to clear/delete\n"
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

    printf("NIM SDK Session Management Sample\n");
    printf("  appkey:     %s\n", args.appkey);
    printf("  account:    %s\n", args.account);
    printf("  token:      %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  assist:     %s\n", g_assist_account);

    if (nim_sample_init(&args, "query_sessions_sample", "query_sessions_db_key_0000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_query, 30000);
}
