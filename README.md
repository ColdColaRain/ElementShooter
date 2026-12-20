# ElementShooter — UE5 联机战术射击（TPS）

> 基于 **Unreal Engine 5.8** 的 C++ 联机射击项目。聚焦服务器权威架构、延迟补偿、元素反应与战术经济系统。
>
> 本仓库仅包含**核心源代码与配置**（`Source` / `Plugins` 源码 / `Config` / `*.uproject`），不含美术资源、构建产物与本地缓存。

---

## 技术栈

| 领域 | 技术 |
|---|---|
| 引擎 | Unreal Engine 5.8（C++17） |
| 网络 | Server-Client RPC（Server / Client / NetMulticast）、属性复制与 OnRep、Steam P2P（OnlineSubsystemSteam + SteamSockets） |
| 战斗 | 自研武器状态机、Hitscan / 投射物 / 霰弹逐弹丸、换弹状态门禁 |
| 同步 | 服务端回溯式 Lag Compensation（FFramePackage + TDoubleLinkedList） |
| UI | UMG（BindWidget）、HUD Z-Order 分层、设置菜单与配置持久化 |
| 其他 | StateTree、EQS、GameInstance 配置存储（`SaveConfig` / `LoadConfig`） |

---

## 核心系统

### 1. 网络架构：服务器权威 + RPC 路由
- 射击、换弹、交互、购买等**关键操作一律经 Server RPC 校验**，客户端只做表现预测。
- 按 **Ownership** 精确路由 Client RPC（如击杀音效 `Client_PlayEliminationSound(KillStreak)`），避免"全员播放"或"本机听不到"。
- `SeamlessTravel` 场景下 GameMode 通过 `HandleSeamlessTravelPlayer` 同步玩家状态与 HUD 初始化。

### 2. 延迟补偿（Lag Compensation）
- `LagCompensationComponent` 以帧快照链表记录玩家位置，服务端命中判定按**开火时刻客户端视角**回溯。
- 针对霰弹枪做逐弹丸特化；对高 Ping 做降级保护，防止回溯过头。

### 3. 元素反应系统
- 统一 `ApplyElement` 入口 + `FindReaction` 查表，支持多元素组合触发反应。
- 反应免疫窗口（5s）与**递归熔断**避免连锁反应失控；`ElementReactionDataAsset` 数据驱动配置。

### 4. 武器与状态机
- `Weapon` 基类派生 Hitscan / Shotgun / Projectile；`CombatState` 管理换弹、开火、下包等互斥状态。
- 换弹期间通过**双重门禁**禁止 E 交互与下包动画误播，解决多人偶发卡死。

### 5. 战术经济
- `EconomyManagementComponent` 服务端权威收支，武器价格表集中维护，开局兜底资金 400。
- `PurchaseBoardWidget` 提供购买面板，含悬停预览与买不起状态提示。

### 6. 比赛流程与 UI
- `LumineMatchState` 管理 BeforeMatch / WarmUp / InMatch / BombPlanted / CoolDown 阶段流转。
- `LumineHUD` + `CharacterOverlay` / `OverheadWidget` / `KillFeedEntryWidget` 等分层渲染，支持队友/敌方可见性区分。
- 设置菜单（灵敏度 0.1~3）通过 `LumineGameInstance` 的 `Config` 属性持久化。

---

## 目录结构

```
ElementShooter/
├── Config/                    # 项目配置（DefaultEngine / DefaultGame / DefaultInput 等）
├── Source/ElementShooter/     # 游戏核心代码（88 头文件 / 79 实现）
│   ├── Public/Private/        # 角色、武器、组件、UI、GameFramework
│   └── Variant_*/             # UE 模板变体参考代码（Combat / Platforming / SideScrolling）
├── Plugins/
│   ├── MultiplayerSessions/   # Steam 会话创建/加入封装
│   └── DreamFX/               # 特效插件（源码部分）
├── ElementShooter.uproject    # 项目描述（UE 5.8）
├── .gitignore                 # 白名单：仅展示核心代码
└── README.md                  # 本说明
```

---

## 本地运行

1. 安装 **Unreal Engine 5.8**，右键 `ElementShooter.uproject` → Generate Visual Studio project files。
2. 用 IDE 打开源码并编译（Development Editor / Win64）。
3. 联机测试需安装并登录 **Steam**；项目使用 `SteamDevAppId=480`（Valve 公开开发测试 ID）。
4. 编辑器内 PIE 勾选 "Use Steam" 或以 Standalone 方式运行多进程测试。

> 注意：本仓库**不含 Content 资源**，克隆后无法直接运行完整关卡，需配合原项目的美术资源包。

---

## 说明

- 敏感信息已脱敏：`DefaultEngine.ini` 中 Android File Server 的 `SecurityToken` 已替换为占位符，本地如需使用请自行重新生成。
- 构建产物（`Binaries` / `Intermediate` / `Saved` / `DerivedDataCache`）与 IDE 文件均通过 `.gitignore` 排除。
