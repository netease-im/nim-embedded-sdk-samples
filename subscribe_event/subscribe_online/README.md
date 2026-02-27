# 在线状态订阅示例

## 场景描述

本示例演示 NIM SDK 事件订阅功能中的**在线状态监听**场景，由两个程序协同完成：

- **subscribe_online_sample**（订阅方 / Account A）：订阅目标账号的在线状态事件，等待推送
- **online_publisher_sample**（被订阅方 / Account B）：登录触发上线事件，等待数秒后登出触发下线事件

### 交互流程

```mermaid
sequenceDiagram
    participant A as Account A<br/>(Subscriber)
    participant Server as NIM Server
    participant B as Account B<br/>(Publisher)

    A->>Server: 1. nim_subscribe_event(type=1, accid=B)
    Server-->>A: 订阅成功 (200)
    Note over A: 等待 B 上线 ...
    B->>Server: 2. nim_client_login
    Server-->>A: 3. push_event: B 上线 (event_value=1)
    Note over A: 收到上线事件推送
    A->>Server: 4. nim_query_subscribe_event 查询订阅关系
    Server-->>A: 返回订阅信息
    A->>Server: 5. nim_unsubscribe_event 取消订阅
    Note over B: 等待 10 秒 ...
    B->>Server: 6. nim_client_logout
    Note over A: 登出退出
    Note over B: 登出退出
```

### 工作原理

NIM SDK 的在线状态事件（`event_type=1`）是**服务器预定义事件**。当用户登录或登出时，NIM 服务器会自动发布对应的在线状态事件：

| event_value | 含义 |
|-------------|------|
| 1 | 登录（上线） |
| 2 | 登出（下线） |
| 3 | 断开连接 |

订阅方只需调用 `nim_subscribe_event` 订阅目标账号的 `event_type=1` 事件，即可通过推送回调收到目标账号的上下线通知。**被订阅方无需额外代码**，正常的登录/登出操作即可触发事件。

## 涉及接口

| 接口 | 用途 | 使用方 |
|------|------|--------|
| `nim_subscribe_event_reg_push_event_cb` | 注册事件推送回调 | Subscriber |
| `nim_subscribe_event_reg_batch_push_event_cb` | 注册批量事件推送回调 | Subscriber |
| `nim_subscribe_event` | 订阅在线状态事件 (type=1) | Subscriber |
| `nim_query_subscribe_event` | 查询订阅关系 | Subscriber |
| `nim_unsubscribe_event` | 取消订阅 | Subscriber |
| `nim_client_init` | 初始化 SDK | Subscriber, Publisher |
| `nim_client_login` | 登录（触发上线事件） | Subscriber, Publisher |
| `nim_client_logout` | 登出（触发下线事件） | Subscriber, Publisher |
| `nim_client_cleanup` | 清理 SDK | Subscriber, Publisher |

## 前置条件

1. 已在云信控制台创建应用，获得 **AppKey**
2. 至少准备 **两个不同的账号**（account + token），分别用于 Subscriber 和 Publisher
3. SDK 已下载（见根目录 [README](../../README.md#获取-sdk)）

## 配置凭证

在根目录的 `.env.local` 中配置凭证（配置方式见根目录 [README](../../README.md#配置凭证)）。本示例需要两套账号：

```ini
NIM_APPKEY=your_app_key_here

# Subscriber（Account A）使用的账号
NIM_ACCOUNT=account_a
NIM_TOKEN=token_a

# Publisher（Account B）使用的账号
NIM_ASSIST_ACCOUNT=account_b
NIM_ASSIST_TOKEN=token_b
```

构建方式见根目录 [README](../../README.md#构建示例)。如只需编译本示例：

```bash
cmake -B build -DCMAKE_PREFIX_PATH=/path/to/nim-sdk
cmake --build build --target subscribe_online_sample online_publisher_sample
```

## 运行方式

需要打开 **两个终端**，先启动订阅方，再启动被订阅方。

### 终端 1：启动订阅方（Account A）

```bash
# 订阅方使用 NIM_ACCOUNT / NIM_TOKEN，订阅 NIM_ASSIST_ACCOUNT（在项目根目录运行）
./build/subscribe_online_sample

# 或显式指定所有参数
./build/subscribe_online_sample \
  --appkey YOUR_APPKEY \
  --account ACCOUNT_A \
  --token TOKEN_A \
  --assist-account ACCOUNT_B
```

### 终端 2：启动被订阅方（Account B）

等待终端 1 显示 `waiting for 'account_b' to come online/offline ...` 后，启动被订阅方：

```bash
# 被订阅方默认使用 NIM_ASSIST_ACCOUNT / NIM_ASSIST_TOKEN（在项目根目录运行）
./build/online_publisher_sample

# 或显式指定账号
./build/online_publisher_sample \
  --appkey YOUR_APPKEY \
  --account ACCOUNT_B \
  --token TOKEN_B
```

## 预期结果

### 终端 1：订阅方输出

```
NIM SDK Online State Subscriber (Account A)
  appkey:  your_appkey
  account: account_a
  token:   *******
  target:  account_b

[init] initializing SDK ...
[init] SDK initialized successfully

[login] logging in ...
[login] step=authenticated(3)  code=200(success)  relogin=false  retrying=false

[login] login succeeded!
[init] registering event push callbacks ...
[init] callbacks registered

[subscribe] subscribing to ONLINE STATE event (type=1) for 'account_b' ...
  ttl=3600s  sync_event=1 (sync immediately)
[subscribe] result: code=200 (success)  event_type=1
[subscribe] subscription to online state events succeeded!
[subscriber] waiting for 'account_b' to come online/offline ...
[subscriber] (start online_publisher_sample in another terminal now)

[push-event] received event push: code=200 (success)
  event_type:   1 (online_state)
  event_value:  1 (login (online))
  publisher:    account_b
  client_type:  64
  nim_config:   {"online":[64]}
  online_clients: [64]
[push-event] total events received: 1

[subscriber] online state event received! Verifying subscription in 2s ...

[query-subscribe] querying subscription for 'account_b' (type=1) ...
[query-subscribe] result: code=200 (success)  event_type=1
[query-subscribe] found 1 subscription(s):
  [0] publisher=account_b  subscriber=account_a  ttl=3600

[unsubscribe] unsubscribing from online state event (type=1) for 'account_b' ...
[unsubscribe] result: code=200 (success)  event_type=1
[unsubscribe] unsubscription succeeded!

[done] online state subscription test completed successfully!
  events received: 1

[logout] logging out ...
[logout] done
[cleanup] cleaning up SDK ...
[cleanup] done
```

### 终端 2：被订阅方输出

```
NIM SDK Online State Publisher (Account B)
  appkey:  your_appkey
  account: account_b
  token:   *******

[publisher] logging in to trigger online state event ...

[init] initializing SDK ...
[init] SDK initialized successfully

[login] logging in ...
[login] step=authenticated(3)  code=200(success)  relogin=false  retrying=false

[login] login succeeded!
[publisher] logged in successfully! Online state event has been published automatically.
[publisher] the subscriber should now receive an online event push.
[publisher] waiting 10 seconds before logout (to trigger offline event) ...

[logout] logging out ...
[logout] done
[cleanup] cleaning up SDK ...
[cleanup] done
```

## 参数说明

### subscribe_online_sample（订阅方）

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 订阅方账号（Account A） |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 被订阅的目标账号（Account B） |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |

### online_publisher_sample（被订阅方）

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 被订阅方账号（Account B） |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |

> 被订阅方默认使用 `.env` 中的 `NIM_ASSIST_ACCOUNT` / `NIM_ASSIST_TOKEN` 作为凭证。

## 注意事项

1. **在线状态事件由服务器自动发布**。被订阅方只需正常登录/登出即可，无需手动调用 `nim_publish_event`。
2. 两个程序必须使用**不同的账号**。
3. 订阅方需要**先启动并完成订阅**，然后被订阅方再登录，订阅方才能收到上线事件。
4. `sync_event=1` 表示订阅后立即同步目标账号的最新在线状态。如果 B 在 A 订阅之前就已在线，A 也能收到同步推送。
5. 在线状态事件的 `nim_config` 字段包含在线客户端类型信息，格式为 `{"online":[1,4]}`，其中数字代表客户端类型（1=Android, 2=iOS, 4=PC, 64=macOS 等）。
