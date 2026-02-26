# 群成员管理示例

演示群组成员管理操作。登录成功后，创建一个普通群组（包含辅助账号），查询所有群的详细信息，邀请辅助账号（演示邀请 API），踢出辅助账号，最后解散群组。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_team_reg_team_event_cb` | 注册群通知回调 |
| `nim_team_create_team_async` | 创建群组 |
| `nim_team_query_all_my_teams_info_async` | 查询所有群详细信息 |
| `nim_team_invite_async` | 邀请成员加入群 |
| `nim_team_kick_async` | 踢出成员 |
| `nim_team_dismiss_async` | 解散群 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/manage_members_sample

# 或通过命令行指定目标账号
./build/manage_members_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册群事件通知回调
2. 创建普通群组，邀请辅助账号
3. 查询我所有群的详细信息（群 ID、名称、类型、成员数）
4. 邀请辅助账号加入群（演示邀请 API）
5. 踢出辅助账号
6. 解散群组
7. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号（群创建者） |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 要邀请/踢出的目标账号 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
