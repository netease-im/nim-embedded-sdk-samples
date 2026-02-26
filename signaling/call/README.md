# 独立信令 —— 呼叫/接听示例

## 场景描述

本示例演示 NIM SDK 独立信令的完整呼叫流程，由两个程序协同完成：

- **signaling_call_sample**（呼叫方/Caller）：发起呼叫，等待对方接听，发送控制指令，关闭频道
- **signaling_callee_sample**（被叫方/Callee）：等待呼叫，接受邀请，加入频道，等待频道关闭

### 交互流程

```mermaid
sequenceDiagram
    participant Caller
    participant Callee

    Caller->>Callee: 1. nim_signaling_call（创建频道 + 加入 + 邀请）<br/>INVITE 通知
    Callee-->>Caller: 2. nim_signaling_accept（接受邀请）<br/>ACCEPT 通知
    Callee->>Caller: 3. nim_signaling_join（加入频道）<br/>JOIN 通知
    Caller->>Callee: 4. nim_signaling_control<br/>CONTROL 通知
    Caller->>Callee: 5. nim_signaling_close<br/>CLOSE 通知
    Note over Callee: 6. 收到 CLOSE，退出
    Note over Caller: 退出
```

## 前置条件

1. 已在云信控制台创建应用，获得 **AppKey**
2. 至少准备 **两个不同的账号**（account + token），分别用于 Caller 和 Callee
3. SDK 已下载（见根目录 [README](../../README.md#获取-sdk)）

## 配置凭证

在根目录的 `.env.local` 中配置凭证（配置方式见根目录 [README](../../README.md#配置凭证)）。本示例需要两套账号：

```ini
NIM_APPKEY=your_app_key_here

# Caller 使用的账号
NIM_ACCOUNT=caller_account
NIM_TOKEN=caller_token

# Callee 使用的账号
NIM_ASSIST_ACCOUNT=callee_account
NIM_ASSIST_TOKEN=callee_token
```

构建方式见根目录 [README](../../README.md#构建示例)。如只需编译信令示例：

```bash
cmake -B build -DCMAKE_PREFIX_PATH=/path/to/nim-sdk
cmake --build build --target signaling_call_sample signaling_callee_sample
```

## 运行方式

需要打开 **两个终端**，先启动被叫方，再启动呼叫方。

### 终端 1：启动被叫方（Callee）

```bash
# 被叫方默认使用 NIM_ASSIST_ACCOUNT / NIM_ASSIST_TOKEN（在项目根目录运行）
./build/signaling_callee_sample

# 或显式指定账号
./build/signaling_callee_sample \
  --appkey YOUR_APPKEY \
  --account CALLEE_ACCOUNT \
  --token CALLEE_TOKEN
```

### 终端 2：启动呼叫方（Caller）

```bash
# 呼叫方使用 NIM_ACCOUNT / NIM_TOKEN，呼叫 NIM_ASSIST_ACCOUNT（在项目根目录运行）
./build/signaling_call_sample

# 或显式指定所有参数
./build/signaling_call_sample \
  --appkey YOUR_APPKEY \
  --account CALLER_ACCOUNT \
  --token CALLER_TOKEN \
  --assist-account CALLEE_ACCOUNT
```

## 预期结果

### 被叫方终端输出

```
NIM SDK Signaling Callee Sample (Callee)
  appkey:  your_appkey
  account: callee_account
  token:   *******

[init] initializing SDK ...
[init] SDK initialized successfully

[login] logging in ...
[login] step=authenticated(3)  code=200(success)  relogin=false  retrying=false

[login] login succeeded!
[callee] registering signaling online notify callback ...
[callee] callback registered
[callee] waiting for incoming call ... (timeout 60s)

[callee] received INVITE from 'caller_account'!
[callee] channel_id: xxxxx
[callee] custom_info: Please join my channel
[callee] will accept invite in 1s ...
[callee] accepting invitation from 'caller_account' ...
[callee] accept result: code=200 (success)
[callee] invitation accepted! Now joining channel ...
[callee] joining channel: xxxxx
[callee] join result: code=200 (success), members=2
[callee] joined channel successfully! Waiting for control messages ...

[callee] channel CLOSED by 'caller_account'
[callee] signaling flow complete!

[logout] logging out ...
[logout] done
[cleanup] cleaning up SDK ...
[cleanup] done
```

### 呼叫方终端输出

```
NIM SDK Signaling Call Sample (Caller)
  appkey:  your_appkey
  account: caller_account
  token:   *******
  callee:  callee_account

[init] initializing SDK ...
[init] SDK initialized successfully

[login] logging in ...
[login] step=authenticated(3)  code=200(success)  relogin=false  retrying=false

[login] login succeeded!
[caller] registering signaling online notify callback ...
[caller] callback registered

[caller] calling 'callee_account' ...
[caller] call result: code=200 (success)
[caller] channel created and joined: xxxxx
[caller] invitation sent to 'callee_account', waiting for response ...

[caller] callee 'callee_account' ACCEPTED the invitation!
[caller] custom_info: callee_accepted
[caller] sending control message in 3s (waiting for callee to join) ...

[caller] 'callee_account' joined the channel
[caller] sending control message to callee ...
[caller] closing channel: xxxxx
[caller] close channel result: code=200 (success)
[caller] channel closed successfully!

[logout] logging out ...
[logout] done
[cleanup] cleaning up SDK ...
[cleanup] done
```

## 涉及接口

| 接口 | 用途 | 使用方 |
|------|------|--------|
| `nim_signaling_call` | 呼叫（创建频道 + 加入 + 邀请对方） | Caller |
| `nim_signaling_accept` | 接受邀请 | Callee |
| `nim_signaling_join` | 加入频道 | Callee |
| `nim_signaling_control` | 发送自定义控制指令 | Caller |
| `nim_signaling_close` | 关闭并销毁频道 | Caller |
| `nim_signaling_reg_online_notify_cb` | 注册在线通知回调 | Caller, Callee |
| `nim_client_init` | 初始化 SDK | Caller, Callee |
| `nim_client_login` | 登录 | Caller, Callee |
| `nim_client_logout` | 登出 | Caller, Callee |
| `nim_client_cleanup` | 清理 SDK | Caller, Callee |

## 注意事项

1. `nim_signaling_accept` 只是接受邀请通知，**不会自动加入频道**。需要额外调用 `nim_signaling_join` 加入频道后，才能接收 control/close 等频道内通知。
2. `nim_signaling_call` 是组合接口，内部依次执行：创建频道 → 加入频道 → 邀请对方。回调的 `opt_res_param` 类型为 `nim_signaling_invite_result_t*`。
3. 呼叫方和被叫方必须使用 **不同的账号**，同一账号无法自己呼叫自己。
4. 如果对方不在线（错误码 10201/10202），开启 `offline_enabled_` 后邀请会存为离线消息。

## 错误码说明

| 错误码 | 含义 |
|--------|------|
| 200 | 成功 |
| 0 | 接口服务异常 |
| 408 | 超时 |
| 10404 | 频道不存在 |
| 10405 | 频道已存在 |
| 10406 | 不在频道内 |
| 10407 | 已经在频道内 |
| 10408 | 邀请不存在或已过期 |
| 10409 | 邀请已拒绝 |
| 10410 | 邀请已接受 |
| 10419 | 频道人数超限 |
| 10201 | 对方云信不在线 |
| 10202 | 对方推送不可达 |
