/*
 * 大肥鱼·植物大战僵尸 Mod 逻辑（重写实现）
 * 纯新增文件，不改第三方原文件之外的行为。
 */
#ifndef PVZP_FISHMOD_H
#define PVZP_FISHMOD_H

#include <string>
#include "../ConstEnums.h"

namespace Sexy { class Graphics; }

class Plant;
class Board;
class LawnApp;

namespace FishMod
{
bool        IsModSeed(SeedType theSeedType);
bool        IsFishPlant(SeedType theSeedType);
bool        IsRiceSeed(SeedType theSeedType);
bool        IsRiceCooker(SeedType theSeedType);
std::string GetName(SeedType theSeedType);
std::string GetToolTip(SeedType theSeedType);
int         GetHealth(SeedType theSeedType);
int         GetCost(SeedType theSeedType);
int         GetRefreshTime(SeedType theSeedType);
int         GetSubclass(SeedType theSeedType);

void        PlantInit(Plant* thePlant);
void        Update(Plant* thePlant);
void        Draw(Plant* thePlant, Sexy::Graphics* g);
void        DrawSeedIcon(Sexy::Graphics* g, SeedType theSeedType, float thePosX, float thePosY);

// 白饭被拖到鱼身上：给这条鱼上 buff
void        OnRicePlanted(Plant* theTargetPlant);

// 僵尸啃食前的拦截：吃了大白饭的 token 鱼短时间无敌，返回 true 表示这一口咬不动
bool        BlockZombieBite(Plant* thePlant);

// 资源：鲸元与大白饭
void        AddYuan(Board* theBoard, int theAmount);
bool        SpendYuan(Board* theBoard, int theAmount);
void        AddRice(Board* theBoard, int theAmount);
bool        TryUseRice(Board* theBoard);

// 屏幕 HUD：鲸元 / 白饭 / 折叠菜单 / 商店面板 / Q弹曲名
void        DrawHUD(Board* theBoard, Sexy::Graphics* g);

// 鼠标：菜单、商店面板、Q弹点歌、锤子、迷你游戏（返回 true 表示这次点击已被 Mod 吃掉）
bool        MouseDown(Board* theBoard, int x, int y, int theClickCount);

// 每帧一次的 Mod 级更新（球、鲸币、Token、回血等）
void        TickBoard(Board* theBoard);

// 从存档读回鲸元总数（Board::InitLevel 调用）
void        LoadProfile(Board* theBoard);

// 新关开始时清空场上 Token（Board::InitLevel 调用）
void        ResetTokens();

// 种子栏补入大肥鱼卡片（Board::Update 每帧调用，内部只生效一次）
void        StockFishCards(Board* theBoard);

// 花 50 鲸元再要一张鱼卡（HUD 的「鱼卡」按钮）
bool        GiveFishCard(Board* theBoard);

// 冒烟自测：设环境变量 PVZ_FISH_AUTOTEST=1 后自动进关并种满十种鱼（无显示器/CI 验证用）
void        AutoTest(LawnApp* theApp, Board* theBoard);

// 封面：整屏背景换成大肥鱼版的插画（TitleScreen::Draw 调用）
void        DrawTitleBackground(Sexy::Graphics* theGraphics, int theWidth, int theHeight);

// 封面：在背景之上叠「大肥鱼版」logo、游动的蓝色大肥鱼与署名
void        DrawTitleForeground(Sexy::Graphics* theGraphics, int theWidth, int theHeight);

// 主菜单：在墓地背景上叠一层大肥鱼桌宠（漂浮、可拖拽）
void        DrawMenuDecoration(Sexy::Graphics* theGraphics, int theWidth, int theHeight);
bool        MenuFishMouseDown(int x, int y);
void        MenuFishMouseDrag(int x, int y);
void        MenuFishMouseUp();
void        MenuFishReset();

// 选关动画：原版从土里伸出的是僵尸手，这里换成大肥鱼的手
void        StartFishHand();
void        UpdateFishHand();
void        DrawFishHand(Sexy::Graphics* theGraphics);
}  // namespace FishMod

#endif  // PVZP_FISHMOD_H
