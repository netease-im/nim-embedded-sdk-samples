# 事件发布与订阅示例

演示如何使用 NIM SDK 的事件订阅功能。登录成功后，注册事件推送回调，依次执行：订阅目标账号的自定义事件 → 发布自定义事件 → 查询订阅关系 → 取消订阅。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_subscribe_event_reg_push_event_cb` | 注册事件推送回调 |
| `nim_subscribe_event_reg_batch_push_event_cb` | 注册批量事件推送回调 |
| `nim_subscribe_event` | 订阅指定账号的事件 |
| `nim_publish_event` | 发布自定义事件 |
| `nim_query_subscribe_event` | 查询订阅关系 |
| `nim_unsubscribe_event` | 取消订阅事件 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/publish_subscribe_sample

# 或通过命令行指定目标账号
./build/publish_subscribe_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册事件推送回调（单条 + 批量）
2. 订阅目标账号的自定义事件（type=100000，ttl=3600s，立即同步最新事件）
3. 发布自定义事件（value=10001，广播类型为在线和离线）
4. 查询与目标账号的订阅关系（打印发布者、订阅者、有效期）
5. 取消订阅目标账号的事件
6. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 要订阅事件的目标账号 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |

## 预期结果

```
NIM SDK Event Publish / Subscribe Sample
  appkey:     your_appkey
  account:    your_account
  token:      *******
  assist:     assist_account

[init] registering event push callbacks ...
[init] callbacks registered

[subscribe] subscribing to custom event (type=100000) for 'assist_account' ...
  ttl=3600s  sync_event=1 (sync immediately)
[subscribe] result: code=200 (success)  event_type=100000
[subscribe] subscription succeeded!

[publish] publishing custom event (type=100000, value=10001) ...
[publish] result: code=200 (success)  event_type=100000
[publish] event published successfully!

[query-subscribe] querying subscription for 'assist_account' (type=100000) ...
[query-subscribe] result: code=200 (success)  event_type=100000
[query-subscribe] found 1 subscription(s):
  [0] publisher=assist_account  subscriber=your_account  ttl=3600

[unsubscribe] unsubscribing from custom event (type=100000) for 'assist_account' ...
[unsubscribe] result: code=200 (success)  event_type=100000
[unsubscribe] unsubscription succeeded!

[done] all operations completed successfully!
```
