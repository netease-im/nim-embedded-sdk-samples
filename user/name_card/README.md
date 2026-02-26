# 用户名片管理示例

演示如何使用 NIM SDK 管理用户名片（资料）。登录成功后，注册用户名片变更通知回调，依次执行：获取本地自己的名片 → 更新自己的名片 → 在线获取自己的名片（验证更新）→ 在线获取另一用户的名片 → 登出清理。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_user_reg_user_name_card_changed_cb` | 注册用户名片变更通知回调 |
| `nim_user_get_user_name_card` | 获取本地缓存的用户名片 |
| `nim_user_update_my_user_name_card` | 更新自己的用户名片 |
| `nim_user_get_user_name_card_online` | 在线查询用户名片 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/name_card_sample

# 自定义昵称
./build/name_card_sample --assist-account TARGET_ACCOUNT --nickname "我的昵称"
```

## 业务流程

1. 注册用户名片变更通知回调
2. 获取本地缓存的自己的名片并打印（accid、昵称、头像、签名、性别等）
3. 更新自己的名片（昵称、签名）
4. 在线获取自己的名片（验证更新是否生效）
5. 在线获取辅助账号的名片
6. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 要查询名片的另一用户账号 |
| `--nickname <NAME>` | 否 | 要设置的昵称，默认 `"NIM_Sample_User"` |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
