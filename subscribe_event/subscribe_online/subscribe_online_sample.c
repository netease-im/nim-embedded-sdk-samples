/**
 * @file subscribe_online_sample.c
 * @brief NIM SDK 在线状态订阅示例 —— 订阅方（Account A）
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 的事件订阅功能监听另一个账号的上下线状态变化。
 *   登录成功后，注册事件推送回调，订阅目标账号（Account B）的在线状态事件
 *   （event_type=1），然后等待目标账号登录/登出触发的在线状态推送。
 *   收到在线状态推送后打印事件详情，再查询订阅关系确认，最后取消订阅并退出。
 *
 *   需要配合 online_publisher_sample 一起运行：
 *     1. 先启动本程序（订阅方），等待订阅完成
 *     2. 再启动 online_publisher_sample（Account B），触发上线事件
 *
 * 涉及接口：
 *   - nim_client_init                          初始化 SDK
 *   - nim_client_login                         登录
 *   - nim_subscribe_event_reg_push_event_cb    注册事件推送回调
 *   - nim_subscribe_event_reg_batch_push_event_cb 注册批量事件推送回调
 *   - nim_subscribe_event                      订阅在线状态事件
 *   - nim_query_subscribe_event                查询订阅关系
 *   - nim_unsubscribe_event                    取消订阅
 *   - nim_client_logout                        登出
 *   - nim_client_cleanup                       清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --assist-account
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN, NIM_ASSIST_ACCOUNT
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   # 终端 1: ./subscribe_online_sample
 *   # 终端 2: ./online_publisher_sample
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"
#include "nim_subscribe_event.h"
#include "nim_subscribe_event_def.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_target_account = NULL;
static int g_events_received = 0;

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_subscribe(void* data);
static void do_query_subscribe(void* data);
static void do_unsubscribe(void* data);

/* ------------------------------------------------------------------ */
/*  Helper: translate online state value to string                     */
/* ------------------------------------------------------------------ */

static const char* online_state_str(int value) {
    switch (value) {
        case kNIMEventOnlineStateValueLogin:
            return "login (online)";
        case kNIMEventOnlineStateValueLogout:
            return "logout (offline)";
        case kNIMEventOnlineStateValueDisconnect:
            return "disconnect";
        default:
            if (value >= kNIMEventOnlineStateValueCustom)
                return "custom";
            return "unknown";
    }
}

/* ------------------------------------------------------------------ */
/*  Push event notification callback                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    char event_json[4096];
} push_event_t;

/**
 * 主线程处理接收到的在线状态事件推送
 */
static void handle_push_event(void* data) {
    push_event_t* ev = (push_event_t*)data;

    printf("\n[push-event] received event push: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));

    if (ev->event_json[0] != '\0') {
        cJSON* root = cJSON_Parse(ev->event_json);
        if (root) {
            cJSON* event_type = cJSON_GetObjectItemCaseSensitive(root, kNIMEventEventType);
            cJSON* event_value = cJSON_GetObjectItemCaseSensitive(root, kNIMEventEventValue);
            cJSON* publisher = cJSON_GetObjectItemCaseSensitive(root, kNIMEventPublisherAccid);
            cJSON* nim_config = cJSON_GetObjectItemCaseSensitive(root, kNIMEventNimConfig);
            cJSON* multi_config = cJSON_GetObjectItemCaseSensitive(root, kNIMEventMultiConfig);
            cJSON* client_type = cJSON_GetObjectItemCaseSensitive(root, kNIMEventClientType);

            int type_val = cJSON_IsNumber(event_type) ? event_type->valueint : -1;
            int state_val = cJSON_IsNumber(event_value) ? event_value->valueint : -1;
            const char* pub_str =
                (cJSON_IsString(publisher) && publisher->valuestring) ? publisher->valuestring : "(unknown)";

            printf(
                "  event_type:   %d (%s)\n", type_val, type_val == kNIMEventTypeOnlineState ? "online_state" : "other");
            printf("  event_value:  %d (%s)\n", state_val, online_state_str(state_val));
            printf("  publisher:    %s\n", pub_str);
            printf("  client_type:  %d\n", cJSON_IsNumber(client_type) ? client_type->valueint : -1);

            if (cJSON_IsString(nim_config) && nim_config->valuestring && nim_config->valuestring[0] != '\0') {
                printf("  nim_config:   %s\n", nim_config->valuestring);

                /* 解析在线客户端类型 */
                cJSON* cfg = cJSON_Parse(nim_config->valuestring);
                if (cfg) {
                    cJSON* online = cJSON_GetObjectItemCaseSensitive(cfg, kNIMEventNimConfigOnlineClient);
                    if (cJSON_IsString(online) && online->valuestring) {
                        printf("  online_clients: %s\n", online->valuestring);
                    } else if (cJSON_IsArray(online)) {
                        char* arr_str = cJSON_PrintUnformatted(online);
                        if (arr_str) {
                            printf("  online_clients: %s\n", arr_str);
                            free(arr_str);
                        }
                    }
                    cJSON_Delete(cfg);
                }
            }

            if (cJSON_IsString(multi_config) && multi_config->valuestring && multi_config->valuestring[0] != '\0') {
                printf("  multi_config: %s\n", multi_config->valuestring);
            }

            cJSON_Delete(root);
        }
    }

    g_events_received++;
    printf("[push-event] total events received: %d\n", g_events_received);

    if (g_events_received >= 1) {
        printf("\n[subscriber] online state event received! Verifying subscription in 2s ...\n");
        nim_loop_post_delayed(do_query_subscribe, NULL, 2000);
    }

    free(ev);
}

/**
 * SDK 事件推送回调（后台线程）
 */
static void on_push_event_callback(int res_code,
    const char* event_info_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    push_event_t* ev = (push_event_t*)calloc(1, sizeof(push_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    if (event_info_json)
        snprintf(ev->event_json, sizeof(ev->event_json), "%s", event_info_json);

    nim_loop_post(handle_push_event, ev);
}

/**
 * SDK 批量事件推送回调（后台线程）
 */
static void on_batch_push_event_callback(int res_code,
    const char* event_list_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    push_event_t* ev = (push_event_t*)calloc(1, sizeof(push_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    if (event_list_json)
        snprintf(ev->event_json, sizeof(ev->event_json), "%s", event_list_json);

    nim_loop_post(handle_push_event, ev);
}

/* ------------------------------------------------------------------ */
/*  Subscribe event callback                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    int event_type;
    char failed_list_json[2048];
} subscribe_event_t;

/**
 * 主线程处理订阅事件结果
 */
static void handle_subscribe_result(void* data) {
    subscribe_event_t* ev = (subscribe_event_t*)data;

    printf("\n[subscribe] result: code=%d (%s)  event_type=%d\n", ev->res_code, nim_sample_res_code_str(ev->res_code),
        ev->event_type);

    if (ev->failed_list_json[0] != '\0') {
        printf("  failed_list: %s\n", ev->failed_list_json);
    }

    if (ev->res_code == kNIMResSuccess) {
        printf("[subscribe] subscription to online state events succeeded!\n");
        printf("[subscriber] waiting for '%s' to come online/offline ...\n", g_target_account);
        printf("[subscriber] (start online_publisher_sample in another terminal now)\n");
    } else {
        fprintf(stderr, "[subscribe] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 订阅事件回调（后台线程）
 */
static void on_subscribe_callback(int res_code,
    int event_type,
    const char* faild_list_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    subscribe_event_t* ev = (subscribe_event_t*)calloc(1, sizeof(subscribe_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    ev->event_type = event_type;
    if (faild_list_json)
        snprintf(ev->failed_list_json, sizeof(ev->failed_list_json), "%s", faild_list_json);

    nim_loop_post(handle_subscribe_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Query subscribe event callback                                     */
/* ------------------------------------------------------------------ */

typedef struct {
    int res_code;
    int event_type;
    char subscribe_list_json[4096];
} query_subscribe_event_t;

/**
 * 主线程处理查询订阅关系结果
 */
static void handle_query_subscribe_result(void* data) {
    query_subscribe_event_t* ev = (query_subscribe_event_t*)data;

    printf("\n[query-subscribe] result: code=%d (%s)  event_type=%d\n", ev->res_code,
        nim_sample_res_code_str(ev->res_code), ev->event_type);

    if (ev->res_code == kNIMResSuccess) {
        if (ev->subscribe_list_json[0] != '\0') {
            cJSON* root = cJSON_Parse(ev->subscribe_list_json);
            if (root && cJSON_IsArray(root)) {
                int count = cJSON_GetArraySize(root);
                printf("[query-subscribe] found %d subscription(s):\n", count);

                for (int i = 0; i < count; i++) {
                    cJSON* item = cJSON_GetArrayItem(root, i);
                    if (!item)
                        continue;

                    cJSON* pub_accid = cJSON_GetObjectItemCaseSensitive(item, kNIMEventSubscribePublisherAccid);
                    cJSON* sub_accid = cJSON_GetObjectItemCaseSensitive(item, kNIMEventSubscribeSubscribeAccid);
                    cJSON* ttl = cJSON_GetObjectItemCaseSensitive(item, kNIMEventSubscribeTTL);

                    printf("  [%d] publisher=%s  subscriber=%s  ttl=%lld\n", i,
                        (cJSON_IsString(pub_accid) && pub_accid->valuestring) ? pub_accid->valuestring : "(unknown)",
                        (cJSON_IsString(sub_accid) && sub_accid->valuestring) ? sub_accid->valuestring : "(unknown)",
                        cJSON_IsNumber(ttl) ? (long long)ttl->valuedouble : 0);
                }

                cJSON_Delete(root);
            } else {
                printf("[query-subscribe] no subscriptions found\n");
                if (root)
                    cJSON_Delete(root);
            }
        } else {
            printf("[query-subscribe] empty result\n");
        }

        /* 查询成功 → 取消订阅 */
        nim_loop_post_delayed(do_unsubscribe, NULL, 1000);
    } else {
        fprintf(
            stderr, "[query-subscribe] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 查询订阅事件回调（后台线程）
 */
static void on_query_subscribe_callback(int res_code,
    int event_type,
    const char* subscribe_list_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    query_subscribe_event_t* ev = (query_subscribe_event_t*)calloc(1, sizeof(query_subscribe_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    ev->event_type = event_type;
    if (subscribe_list_json)
        snprintf(ev->subscribe_list_json, sizeof(ev->subscribe_list_json), "%s", subscribe_list_json);

    nim_loop_post(handle_query_subscribe_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Unsubscribe event callback                                         */
/* ------------------------------------------------------------------ */

/**
 * 主线程处理取消订阅结果
 */
static void handle_unsubscribe_result(void* data) {
    subscribe_event_t* ev = (subscribe_event_t*)data;

    printf("\n[unsubscribe] result: code=%d (%s)  event_type=%d\n", ev->res_code, nim_sample_res_code_str(ev->res_code),
        ev->event_type);

    if (ev->failed_list_json[0] != '\0') {
        printf("  failed_list: %s\n", ev->failed_list_json);
    }

    if (ev->res_code == kNIMResSuccess) {
        printf("[unsubscribe] unsubscription succeeded!\n");
        printf("\n[done] online state subscription test completed successfully!\n");
        printf("  events received: %d\n", g_events_received);
        nim_sample_set_result(0);
    } else {
        fprintf(stderr, "[unsubscribe] failed: code=%d (%s)\n", ev->res_code, nim_sample_res_code_str(ev->res_code));
    }

    nim_sample_logout_and_exit(NULL);

    free(ev);
}

/**
 * SDK 取消订阅事件回调（后台线程）
 */
static void on_unsubscribe_callback(int res_code,
    int event_type,
    const char* faild_list_json,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    subscribe_event_t* ev = (subscribe_event_t*)calloc(1, sizeof(subscribe_event_t));
    if (!ev)
        return;

    ev->res_code = res_code;
    ev->event_type = event_type;
    if (faild_list_json)
        snprintf(ev->failed_list_json, sizeof(ev->failed_list_json), "%s", faild_list_json);

    nim_loop_post(handle_unsubscribe_result, ev);
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

static void do_subscribe(void* data) {
    (void)data;

    /* 构建订阅用户列表 JSON 数组 */
    cJSON* accid_array = cJSON_CreateArray();
    cJSON_AddItemToArray(accid_array, cJSON_CreateString(g_target_account));
    char* accid_list_json = cJSON_PrintUnformatted(accid_array);
    cJSON_Delete(accid_array);

    printf("\n[subscribe] subscribing to ONLINE STATE event (type=%d) for '%s' ...\n", kNIMEventTypeOnlineState,
        g_target_account);
    printf("  ttl=3600s  sync_event=%d (sync immediately)\n", kNIMEventSubscribeSyncTypeSync);

    nim_subscribe_event(kNIMEventTypeOnlineState, /* event_type: 在线状态事件 */
        3600,                                     /* ttl: 订阅有效期 3600 秒 */
        kNIMEventSubscribeSyncTypeSync,           /* sync_event: 订阅后立即同步最新事件 */
        accid_list_json,                          /* accid_list_json: 用户列表 */
        "",                                       /* json_extension */
        on_subscribe_callback,                    /* cb */
        NULL);                                    /* user_data */

    free(accid_list_json);
}

static void do_query_subscribe(void* data) {
    (void)data;

    /* 构建查询用户列表 JSON 数组 */
    cJSON* accid_array = cJSON_CreateArray();
    cJSON_AddItemToArray(accid_array, cJSON_CreateString(g_target_account));
    char* accid_list_json = cJSON_PrintUnformatted(accid_array);
    cJSON_Delete(accid_array);

    printf("\n[query-subscribe] querying subscription for '%s' (type=%d) ...\n", g_target_account,
        kNIMEventTypeOnlineState);

    nim_query_subscribe_event(kNIMEventTypeOnlineState, /* event_type */
        accid_list_json,                                /* accid_list_json */
        "",                                             /* json_extension */
        on_query_subscribe_callback,                    /* cb */
        NULL);                                          /* user_data */

    free(accid_list_json);
}

static void do_unsubscribe(void* data) {
    (void)data;

    /* 构建取消订阅用户列表 JSON 数组 */
    cJSON* accid_array = cJSON_CreateArray();
    cJSON_AddItemToArray(accid_array, cJSON_CreateString(g_target_account));
    char* accid_list_json = cJSON_PrintUnformatted(accid_array);
    cJSON_Delete(accid_array);

    printf("\n[unsubscribe] unsubscribing from online state event (type=%d) for '%s' ...\n", kNIMEventTypeOnlineState,
        g_target_account);

    nim_unsubscribe_event(kNIMEventTypeOnlineState, /* event_type */
        accid_list_json,                            /* accid_list_json */
        "",                                         /* json_extension */
        on_unsubscribe_callback,                    /* cb */
        NULL);                                      /* user_data */

    free(accid_list_json);
}

static void do_register_and_start(void* data) {
    (void)data;
    printf("[init] registering event push callbacks ...\n");
    nim_subscribe_event_reg_push_event_cb("", on_push_event_callback, NULL);
    nim_subscribe_event_reg_batch_push_event_cb("", on_batch_push_event_callback, NULL);
    printf("[init] callbacks registered\n");
    do_subscribe(NULL);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Online State Subscriber — subscribes to another account's online/offline events.\n"
        "\n"
        "Options:\n"
        "  --appkey          <APPKEY>   Application key\n"
        "  --account         <ACCOUNT>  Subscriber account (Account A)\n"
        "  --token           <TOKEN>    Login token\n"
        "  --assist-account  <ACCOUNT>  Target account to monitor (Account B)\n"
        "  --env-dir         <DIR>      Directory containing .env / .env.local\n"
        "  --help                       Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  # Terminal 1 (subscriber): ./%s\n"
        "  # Terminal 2 (publisher):  ./online_publisher_sample\n",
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

    g_target_account = cli_assist_account ? cli_assist_account : nim_env_get("NIM_ASSIST_ACCOUNT", NULL);

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_target_account) {
        fprintf(stderr, "Error: missing --assist-account (or NIM_ASSIST_ACCOUNT)\n");
        return 1;
    }

    printf("NIM SDK Online State Subscriber (Account A)\n");
    printf("  appkey:  %s\n", args.appkey);
    printf("  account: %s\n", args.account);
    printf("  token:   %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  target:  %s\n", g_target_account);

    if (nim_sample_init(&args, "subscribe_online_sample", "sub_online_db_key_00000000000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_start, 60000);
}
