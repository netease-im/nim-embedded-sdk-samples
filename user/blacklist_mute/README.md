# 黑名单 / 静音名单管理示例

演示如何使用 NIM SDK 管理黑名单和静音名单。登录成功后，注册用户特殊关系变更通知回调，依次执行：添加黑名单 → 添加静音 → 查询黑名单/静音列表 → 移除黑名单 → 移除静音。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_user_reg_special_relationship_changed_cb` | 注册用户特殊关系变更通知回调 |
| `nim_user_set_black` | 设置/取消黑名单 |
| `nim_user_set_mute` | 设置/取消静音 |
| `nim_user_get_mute_blacklist` | 获取黑名单/静音名单 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/blacklist_mute_sample

# 或通过命令行指定目标账号
./build/blacklist_mute_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册用户特殊关系变更通知回调
2. 添加目标账号到黑名单
3. 添加目标账号到静音名单
4. 查询黑名单/静音名单（打印所有条目）
5. 从黑名单移除目标账号
6. 从静音名单移除目标账号
7. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 要加入黑名单/静音的目标账号 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
