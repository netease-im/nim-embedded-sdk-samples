/**
 * @file nim_sample_util.h
 * @brief Sample 公共工具 —— SDK 初始化、登录/登出、错误码解析等
 *
 * 将所有 Sample 共用的初始化、登录、登出、清理逻辑统一到此模块，
 * 每个 Sample 只需关注自身的业务逻辑。
 *
 * 典型用法：
 * @code
 *   // 1. 解析公共 CLI 参数 + 加载 .env
 *   nim_sample_args_t args;
 *   int first_extra = nim_sample_parse_args(argc, argv, &args);
 *   // first_extra 之后是 sample 自己的参数，需自行解析
 *
 *   // 2. 一站式 SDK 初始化 + 事件循环初始化
 *   if (nim_sample_init("my_sample", "my_db_key_000000000000") != 0)
 *       return 1;
 *
 *   // 3. 注册场景相关的全局回调（可选）
 *   nim_friend_reg_changed_cb("", on_friend_change, NULL);
 *
 *   // 4. 登录并运行事件循环（阻塞直到 nim_sample_logout_and_exit 被调用）
 *   //    on_login_ok 在登录成功后被 post 到主线程执行
 *   int rc = nim_sample_login_and_run(do_my_business, 30000);
 *   return rc;
 * @endcode
 */

#ifndef NIM_SAMPLES_COMMON_NIM_SAMPLE_UTIL_H_
#define NIM_SAMPLES_COMMON_NIM_SAMPLE_UTIL_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/*  String helpers                                                     */
/* ------------------------------------------------------------------ */

/** 将 NIMLoginStep 枚举值转换为可读字符串 */
const char* nim_sample_login_step_str(int step);

/**
 * 将 NIMResCode 枚举值转换为可读字符串
 *
 * 包含所有 Sample 用到的错误码（superset）。
 */
const char* nim_sample_res_code_str(int code);

/* ------------------------------------------------------------------ */
/*  Data directory                                                     */
/* ------------------------------------------------------------------ */

/**
 * 生成 SDK 数据目录的绝对路径。
 *
 * Windows: %LOCALAPPDATA%\nim_<sample_name>
 * macOS/Linux: $HOME/.nim_<sample_name>
 *
 * @param sample_name  Sample 名称，如 "login_sample"
 * @return 指向静态缓冲区的指针（不可 free，非线程安全）
 */
const char* nim_sample_get_data_dir(const char* sample_name);

/* ------------------------------------------------------------------ */
/*  CLI argument parsing                                               */
/* ------------------------------------------------------------------ */

/** 公共参数解析结果 */
typedef struct {
    const char* appkey;  /**< --appkey 或 NIM_APPKEY */
    const char* account; /**< --account 或 NIM_ACCOUNT */
    const char* token;   /**< --token 或 NIM_TOKEN */
    const char* env_dir; /**< --env-dir */
    bool help;           /**< --help / -h */
} nim_sample_args_t;

/**
 * 解析公共 CLI 参数（--appkey, --account, --token, --env-dir, --help）。
 *
 * 自动调用 nim_env_load() 加载 .env 文件，并合并环境变量。
 * 不认识的参数会被跳过（不报错），Sample 可在返回后自行处理 argv。
 *
 * @param argc       命令行参数数量
 * @param argv       命令行参数数组
 * @param[out] args  解析结果
 */
void nim_sample_parse_args(int argc, char* argv[], nim_sample_args_t* args);

/**
 * 校验必需参数是否齐全，缺少的打印提示。
 *
 * @param args  已解析的公共参数
 * @param prog  程序名（用于 usage 提示）
 * @return true = 参数齐全，false = 有缺失
 */
bool nim_sample_validate_args(const nim_sample_args_t* args, const char* prog);

/* ------------------------------------------------------------------ */
/*  SDK init / login / logout / cleanup                                */
/* ------------------------------------------------------------------ */

/**
 * 一站式 SDK 初始化 + 事件循环初始化。
 *
 * 内部流程：
 *   1. build_init_config(appkey, db_key)
 *   2. nim_client_init(data_dir, "", config)
 *   3. nim_loop_init()
 *
 * @param args         已解析的公共参数（需含 appkey）
 * @param sample_name  Sample 名称（用于数据目录）
 * @param db_key       数据库加密 key（≤32 字符）
 * @return 0 成功，非 0 失败（已打印错误信息）
 */
int nim_sample_init(const nim_sample_args_t* args, const char* sample_name, const char* db_key);

/**
 * 登录并阻塞运行事件循环。
 *
 * 内部流程：
 *   1. nim_client_login(...)
 *   2. 设置超时保护
 *   3. 登录成功 → post on_login_ok 到主线程
 *   4. 登录失败 → 自动 logout → cleanup → 返回
 *   5. nim_loop_run()（阻塞）
 *   6. nim_loop_destroy()
 *
 * @param args         已解析的公共参数
 * @param on_login_ok  登录成功后 post 到主线程的回调（业务入口）
 * @param timeout_ms   登录超时毫秒数（如 30000）
 * @return 0 = 业务流程成功（nim_sample_set_result(0) 被调用），非 0 = 失败
 */
int nim_sample_login_and_run(const nim_sample_args_t* args, void (*on_login_ok)(void* data), int timeout_ms);

/**
 * 设置业务结果码。
 *
 * 在业务回调中调用以指示最终结果。
 * nim_sample_login_and_run 返回时会检查此值。
 *
 * @param result  0 = 成功，其他 = 失败
 */
void nim_sample_set_result(int result);

/**
 * 触发 logout → cleanup → stop event loop 链。
 *
 * 签名兼容 nim_loop_callback，可直接传入 nim_loop_post / nim_loop_post_delayed。
 * 可从任何主线程回调中调用。nim_loop_run() 将在清理完成后返回。
 */
void nim_sample_logout_and_exit(void* data);

#ifdef __cplusplus
}
#endif

#endif /* NIM_SAMPLES_COMMON_NIM_SAMPLE_UTIL_H_ */
