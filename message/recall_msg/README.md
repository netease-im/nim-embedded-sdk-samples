# 撤回消息示例

演示如何使用 NIM SDK 撤回一条已发送的 P2P 文本消息。登录成功后，先发送一条文本消息，等待发送成功回执后延迟 2 秒撤回该消息，并通过撤回通知回调接收撤回结果。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_talk_reg_ack_cb` | 注册发送消息回执回调 |
| `nim_talk_send_msg` | 发送消息 |
| `nim_talk_recall_msg` | 撤回消息 |
| `nim_talk_reg_recall_msg_cb` | 注册撤回消息通知回调 |
| `nim_tool_get_uuid` | 生成消息客户端 ID |
| `nim_global_free_buf` | 释放 SDK 内部分配的内存 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/recall_msg_sample

# 或通过命令行指定目标账号
./build/recall_msg_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册发送回执回调和撤回通知回调
2. 发送一条文本消息给目标账号
3. 收到发送成功回执后，延迟 2 秒撤回该消息
4. 收到撤回结果回调后登出

## 注意事项

- 撤回时间超过服务器配置的有效期（默认 2 分钟）会返回错误码 508
- 接收方和发送方必须是不同账号（SDK 不允许撤回发给自己的消息）

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 发送方账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 接收方账号（需与发送方不同） |
| `--message <TEXT>` | 否 | 消息内容，默认 `"Hello, I will recall this!"` |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
