# 发送/接收消息示例

演示如何使用 NIM SDK 实现 P2P 文本消息的收发。登录成功后，注册消息接收回调，发送一条文本消息给指定用户，等待发送回执和可能的回复消息，然后登出。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_talk_reg_ack_cb` | 注册发送消息回执回调 |
| `nim_talk_reg_receive_cb` | 注册接收消息回调 |
| `nim_talk_send_msg` | 发送消息 |
| `nim_tool_get_uuid` | 生成消息客户端 ID |
| `nim_global_free_buf` | 释放 SDK 内部分配的内存 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/send_receive_sample

# 或通过命令行指定目标账号
./build/send_receive_sample --assist-account TARGET_ACCOUNT

# 自定义消息内容
./build/send_receive_sample --assist-account TARGET_ACCOUNT --message "你好！"
```

## 业务流程

1. 注册消息发送回执回调和接收消息回调
2. 构造 P2P 文本消息 JSON，发送给目标账号
3. 收到发送回执后等待 5 秒（等待可能的回复消息）
4. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 发送方账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 接收方账号（需与发送方不同） |
| `--message <TEXT>` | 否 | 消息内容，默认 `"Hello from NIM SDK!"` |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
