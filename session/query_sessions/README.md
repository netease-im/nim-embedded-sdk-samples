# 最近会话管理示例

演示如何使用 NIM SDK 管理最近会话列表。登录成功后，注册会话变更通知回调，查询所有最近会话并打印，获取未读消息总数，然后对指定会话清零未读数、删除该会话，最后删除所有会话。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_session_reg_change_cb` | 注册会话变更通知回调 |
| `nim_session_query_all_recent_session_async` | 查询所有最近会话 |
| `nim_session_get_all_unread_count` | 获取未读消息总数（同步接口） |
| `nim_session_set_unread_count_zero_async` | 清零指定会话未读数 |
| `nim_session_delete_recent_session_async` | 删除指定会话 |
| `nim_session_delete_all_recent_session_async` | 删除所有会话 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/query_sessions_sample

# 或通过命令行指定目标账号
./build/query_sessions_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册会话变更通知回调
2. 查询所有最近会话并打印（会话 ID、类型、未读数、最后一条消息等）
3. 获取所有会话的未读消息总数
4. 清零指定 P2P 会话的未读数
5. 删除指定 P2P 会话
6. 删除所有最近会话
7. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 目标 P2P 会话账号 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
