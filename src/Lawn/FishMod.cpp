/*
 * 大肥鱼植物大战僵尸 - Mod 逻辑（重写实现）
 */
#include "FishMod.h"

#include "Board.h"
#include "CutScene.h"
#include "Plant.h"
#include "SeedPacket.h"
#include "Zombie.h"
#include "../LawnApp.h"
#include "../ConstEnums.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../SexyAppFramework/graphics/Graphics.h"
#include "../SexyAppFramework/graphics/Image.h"
#include "../SexyAppFramework/graphics/SharedImage.h"
#include "../SexyAppFramework/paklib/PakInterface.h"
#include "../SexyAppFramework/sound/MusicInterface.h"
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// debug log: fishmod.log in the working directory
// ---------------------------------------------------------------------------
static FILE* sFishLog = nullptr;

static void FishLog(const char* theFormat, ...)
{
	if (sFishLog == nullptr)
	{
		sFishLog = fopen("fishmod.log", "w");
		if (sFishLog == nullptr)
		{
			return;
		}
	}

	va_list anArgs;
	va_start(anArgs, theFormat);
	vfprintf(sFishLog, theFormat, anArgs);
	va_end(anArgs);
	fputc('\n', sFishLog);
	fflush(sFishLog);
}

namespace FishMod
{
namespace
{

// Q弹曲库与商店状态（实现见文件后半「Q弹大肥鱼曲库」一节）
static Plant*	sQtanSinger = nullptr;		// 正在唱歌的 Q弹大肥鱼（场上只能有一只）
static int32_t	sQtanFull = 0;				// 吃大白饭后全屏 Q弹的剩余帧数
static bool		sShopOpen = false;
static bool		sHammerArmed = false;
static int32_t	sHammerCooldown = 0;		// 挥锤后的冷却帧数
static constexpr int cHammerCost = 500;
static constexpr int cHammerCooldown = 240;
static SharedImageRef sSteelPot;
static SharedImageRef sGunImage;

// 打枪鱼的子弹：飞过去打伤害，顺便把僵尸往后推一小段
struct FishBullet
{
	float	mX;
	float	mY;
	float	mVX;
	int32_t	mDamage;
	int32_t	mRow;
	int32_t	mLife;
};

static std::vector<FishBullet>	sBullets;
static SharedImageRef			sBulletImage;

// 场上 Token：token来 产出来，点一下收进鲸元，干饭鱼会自动吸
struct TokenItem
{
	float	mX;
	float	mY;
	int32_t	mLife;
	int32_t	mValue;		// 本体 token 值钱（2），防具便宜（1）
};

static std::vector<TokenItem> sTokens;
static SharedImageRef sTokenImage;
static constexpr int cMaxTokens = 12;
static constexpr int cTokenLife = 1800;

// 迷你游戏一：Claude 踢球（点按钮 → 力度条来回摆 → 再点一下踢出去）
struct KickBall
{
	float	mX;
	float	mY;
	float	mVX;
	int32_t	mDamage;
	int32_t	mLife;
};

static std::vector<KickBall>	sBalls;
static SharedImageRef			sBallImage;
static bool						sKickAiming = false;
static int32_t					sKickPhase = 0;
static int32_t					sKickHits = 0;
static int32_t					sKickHint = 0;		// >0 时显示提示文字

// 迷你游戏二：赚取鲸币（30 秒内点掉天上掉下来的鲸币）
struct CoinDrop
{
	float	mX;
	float	mY;
	float	mVY;
	int32_t	mLife;
	int32_t	mValue;
};

static std::vector<CoinDrop>	sCoins;
static SharedImageRef			sCoinImage;
static int32_t					sCoinTime = 0;		// >0 时游戏进行中，单位帧
static int32_t					sCoinScore = 0;
static std::string				sCoinResult;
static int32_t					sCoinResultLife = 0;
static constexpr int32_t		cCoinGameFrames = 1800;
static constexpr int32_t		cCoinTarget = 3200;	// 原版「赚取鲸币」目标 3200 元

// 种子栏里的鱼卡：开局替换末尾几格，之后靠「鱼卡」按钮继续补
static Board*					sStockedBoard = nullptr;
static int32_t					sFishCardCycle = 0;
static const SeedType cFishStartCards[] = {
	SeedType::SEED_EATRICEFISH, SeedType::SEED_USERSUNFLOWER, SeedType::SEED_GUNFISH, SeedType::SEED_BLUEFISH };
static const SeedType cFishExtraCards[] = {
	SeedType::SEED_TOKENFISH, SeedType::SEED_QTANFISH, SeedType::SEED_GPTFISH,
	SeedType::SEED_CLAUDE, SeedType::SEED_RICECOOKER, SeedType::SEED_RICE };
static constexpr int32_t cFishStartCount = 4;
static constexpr int32_t cFishExtraCount = 6;

static int32_t	RateFor(Plant* thePlant, int32_t theTicks);

struct FrameSeq
{
	const char*		theDir;
	const char*		thePrefix;
	int32_t			theDigits;
	int32_t			theCount;
	int32_t			theTicksPerFrame;
	bool			theLoop;
	int32_t			theOffset = 0;  // 序列里第一帧的编号（claude 缺 0001-0005，从 0006 起）
};

struct ModSeedDesc
{
	const FrameSeq*	theSeqs;
	int32_t			theSeqCount;
	int32_t			theHealth;
	int32_t			theCost;
	int32_t			theRefreshTime;
	int32_t			theSubclass;
	const char*		theName;
	const char*		theToolTip;
};

static const FrameSeq cBluefishSeqs[] = {
	{ "images/bluefish", "idle_", 2, 49, 8, true },
	{ "images/bluefish", "attack_", 3, 241, 6, false },
};

static const FrameSeq cGunfishSeqs[] = {
	{ "images/gunfish", "prepare_", 3, 121, 6, true },
	{ "images/gunfish", "attack_", 3, 97, 6, true },
	{ "images/gunfish", "aim_", 3, 50, 6, true },
	{ "images/gunfish", "moyu_", 3, 97, 8, true },
};

static const FrameSeq cTokenfishSeqs[] = {
	{ "images/tokenfish", "idle_", 3, 97, 6, true },
	{ "images/tokenfish", "attack_", 3, 97, 6, true },
};

static const FrameSeq cQtanfishSeqs[] = {
	{ "images/qtanfish", "qtan_", 4, 105, 7, true },
};

static const FrameSeq cGptfishSeqs[] = {
	{ "images/gptfish", "gpt_idle_", 4, 97, 7, true },
	{ "images/gptfish", "gpt_paint_", 4, 78, 7, true },
	{ "images/gptfish", "gpt_qidle_", 4, 97, 7, true },
	{ "images/gptfish", "gpt_qpaint_", 4, 66, 7, true },
};

static const FrameSeq cEatriceSeqs[] = {
	{ "images/eatrice", "idle_", 4, 97, 7, true },
	{ "images/eatrice", "eat_", 4, 204, 6, true },
};

static const FrameSeq cUsersunflowerSeqs[] = {
	{ "images/usersunflower", "idle_", 4, 97, 7, true },
	{ "images/usersunflower", "wave_", 4, 97, 7, true },
};

static const FrameSeq cClaudeSeqs[] = {
	{ "images/claude", "claude_", 4, 115, 7, true, 6 },
};

static const FrameSeq cRicecookerSeqs[] = {
	{ "images/bigrice", "cook_", 4, 97, 7, true },
	{ "images/bigrice", "done_", 4, 97, 7, true },
};

#define FISH_SEQ_COUNT(ARR) static_cast<int32_t>(sizeof(ARR) / sizeof((ARR)[0]))

static const ModSeedDesc cSeeds[] = {
	{ cBluefishSeqs, FISH_SEQ_COUNT(cBluefishSeqs), 300, 100, 750, 0, "\xe8\x93\x9d\xe8\x89\xb2\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc", "\xe6\x88\xb4\xe9\x92\xa2\xe7\x9b\x86\xef\xbc\x8c\xe7\xa0\xb8\xe5\x83\xb5\xe5\xb0\xb8" },
	{ cGunfishSeqs, FISH_SEQ_COUNT(cGunfishSeqs), 300, 200, 750, 0, "\xe6\x89\x93\xe6\x9e\xaa\xe8\x93\x9d\xe8\x89\xb2\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc", "\xe5\xb0\x84\xe5\x87\xba\xe8\x83\xbd\xe5\x87\xbb\xe9\x80\x80\xe7\x9a\x84\xe5\xad\x90\xe5\xbc\xb9" },
	{ cTokenfishSeqs, FISH_SEQ_COUNT(cTokenfishSeqs), 300, 50, 750, 0, "token\xe6\x9d\xa5", "\xe6\x8e\xa0\xe5\xa4\xba\xe5\x83\xb5\xe5\xb0\xb8\xe7\x9a\x84token" },
	{ cQtanfishSeqs, FISH_SEQ_COUNT(cQtanfishSeqs), 300, 175, 750, 0, "Q\xe5\xbc\xb9\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc", "\xe5\x94\xaf\xe4\xb8\x80\xe6\xad\x8c\xe5\xa7\xac" },
	{ cGptfishSeqs, FISH_SEQ_COUNT(cGptfishSeqs), 300, 150, 750, 0, "\xe8\x82\xa5\xe9\xb1\xbc\xe7\x94\xbb\xe5\xb8\x88", "\xe7\x94\xbb\xe5\x87\xba\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc\xe5\x8d\xa1\xe7\x89\x8c" },
	{ cEatriceSeqs, FISH_SEQ_COUNT(cEatriceSeqs), 300, 175, 750, 0, "\xe5\xb9\xb2\xe9\xa5\xad\xe9\xb1\xbc", "\xe4\xbf\x9d\xe6\x8a\xa4\xe9\x98\xb3\xe5\x85\x89\xe8\xb5\x9a\xe7\xa1\xac\xe5\xb8\x81" },
	{ cUsersunflowerSeqs, FISH_SEQ_COUNT(cUsersunflowerSeqs), 300, 50, 750, 0, "\xe7\x94\xa8\xe6\x88\xb7\xe4\xb8\x8e\xe5\x90\x91\xe6\x97\xa5\xe8\x91\xb5", "\xe4\xb8\x80\xe8\xb5\xb7\xe7\x94\x9f\xe4\xba\xa7\xe9\x98\xb3\xe5\x85\x89\xe5\x92\x8c\xe7\xa1\xac\xe5\xb8\x81" },
	{ cClaudeSeqs, FISH_SEQ_COUNT(cClaudeSeqs), 300, 350, 750, 0, "\xe5\xa4\xa7\xe5\xb0\x8f\xe5\xa7\x90", "\xe5\x8e\x8b\xe6\xa6\xa8\xe7\x94\xa8\xe6\x88\xb7\xe5\x86\x8d\xe8\xb8\xa2\xe9\xa3\x9e" },
	{ cRicecookerSeqs, FISH_SEQ_COUNT(cRicecookerSeqs), 300, 100, 750, 0, "\xe7\x94\xb5\xe9\xa5\xad\xe7\x85\xb2", "\xe4\xba\xa7\xe5\x87\xba\xe7\x99\xbd\xe9\xa5\xad\xef\xbc\x8c\xe5\x96\x82\xe7\xbb\x99\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc" },
	{ nullptr, 0, 300, 25, 750, 0, "\xe7\x99\xbd\xe9\xa5\xad", "\xe7\xa7\x8d\xe5\x88\xb0\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc\xe8\xba\xab\xe4\xb8\x8a\xef\xbc\x8c\xe5\x96\x82\xe5\xae\x83\xe5\x90\x83\xe9\xa5\xad" },
};

static constexpr int32_t cSeedCount = static_cast<int32_t>(sizeof(cSeeds) / sizeof(cSeeds[0]));
static constexpr int32_t cMaxStates = 4;
static constexpr int32_t cMaxFrames = 256;

struct FrameCache
{
	SharedImageRef	theFrames[cMaxStates][cMaxFrames];
	bool	theLoaded[cMaxStates];
};

static FrameCache sFrameCache[cSeedCount]{};

static int32_t SeedIndex(SeedType theSeedType)
{
	return static_cast<int32_t>(theSeedType) - static_cast<int32_t>(SeedType::SEED_BLUEFISH);
}

static bool ValidIndex(int32_t theIndex)
{
	return theIndex >= 0 && theIndex < cSeedCount;
}

static const ModSeedDesc& DescOf(int32_t theIndex)
{
	return cSeeds[theIndex];
}

static const FrameSeq* SeqOf(int32_t theIndex, int32_t theState, int32_t* theCount)
{
	const ModSeedDesc& aDesc = DescOf(theIndex);
	if (theState < 0 || theState >= aDesc.theSeqCount || aDesc.theSeqs == nullptr)
	{
		*theCount = 0;
		return nullptr;
	}
	*theCount = aDesc.theSeqs[theState].theCount;
	return &aDesc.theSeqs[theState];
}

static Image* LoadFrame(SeedType theSeedType, int32_t theState, int32_t theFrame)
{
	int32_t aIndex = SeedIndex(theSeedType);
	if (!ValidIndex(aIndex) || theState < 0 || theState >= cMaxStates)
	{
		return nullptr;
	}

	FrameCache& aCache = sFrameCache[aIndex];
	if (!aCache.theLoaded[theState])
	{
		int32_t aCount = 0;
		const FrameSeq* aSeq = SeqOf(aIndex, theState, &aCount);
		if (aSeq != nullptr)
		{
			for (int32_t i = 0; i < aCount && i < cMaxFrames; i++)
			{
				std::string aPath = std::format("{}/{}{:0{}}.png", aSeq->theDir, aSeq->thePrefix,
					i + aSeq->theOffset, aSeq->theDigits);
				if (gPakInterface == nullptr || gSexyAppBase == nullptr || !gPakInterface->Contains(aPath))
				{
					FishLog("[miss] %s", aPath.c_str());
					continue;
				}

				bool aIsNew = false;
				// Keep the SharedImageRef: a bare Image* lets the refcount drop to zero and
				// CleanSharedImages then frees the texture, so later use is a wild pointer
				// (this was the 0xc0000005 crash).
				aCache.theFrames[theState][i] = gSexyAppBase->GetSharedImage(aPath, "", &aIsNew);
			}
		}
		aCache.theLoaded[theState] = true;
	}

	if (theFrame < 0 || theFrame >= cMaxFrames)
	{
		return nullptr;
	}
	return aCache.theFrames[theState][theFrame];
}

static Image* CurrentFrame(Plant* thePlant)
{
	int32_t aState = thePlant->mFishState;
	int32_t aFrame = thePlant->mFishFrame;
	int32_t aCount = 0;
	if (SeqOf(SeedIndex(thePlant->mSeedType), aState, &aCount) == nullptr || aCount <= 0)
	{
		return nullptr;
	}
	if (aFrame < 0)
	{
		aFrame = 0;
	}
	if (aFrame >= aCount)
	{
		aFrame = aCount - 1;
	}
	Image* aImage = LoadFrame(thePlant->mSeedType, aState, aFrame);
	if (aImage == nullptr)
	{
		// 某一帧缺失时退回第一帧，不要留空画
		aImage = LoadFrame(thePlant->mSeedType, aState, 0);
	}
	return aImage;
}

static void SetState(Plant* thePlant, int32_t theState)
{
	thePlant->mFishState = theState;
	thePlant->mFishFrame = 0;
	thePlant->mFishTick = 0;
}

static void AdvanceAnimation(Plant* thePlant)
{
	int32_t aIndex = SeedIndex(thePlant->mSeedType);
	int32_t aCount = 0;
	const FrameSeq* aSeq = SeqOf(aIndex, thePlant->mFishState, &aCount);
	if (aSeq == nullptr || aCount <= 0)
	{
		return;
	}

	thePlant->mFishTick++;
	if (thePlant->mFishTick < aSeq->theTicksPerFrame)
	{
		return;
	}
	thePlant->mFishTick = 0;
	thePlant->mFishFrame++;

	if (thePlant->mFishFrame < aCount)
	{
		return;
	}
	if (aSeq->theLoop)
	{
		thePlant->mFishFrame = 0;
	}
	else
	{
		thePlant->mFishFrame = aCount - 1;
	}
}

static Zombie* FindZombieAhead(Plant* thePlant, int32_t theMaxDistance)
{
	Board* aBoard = thePlant->mBoard;
	if (aBoard == nullptr)
	{
		return nullptr;
	}

	Zombie* aBest = nullptr;
	float aBestX = 0.0f;
	for (Zombie* aZombie : aBoard->mZombies)
	{
		if (aZombie == nullptr || aZombie->mDead || aZombie->mRow != thePlant->mRow)
		{
			continue;
		}
		if (aZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
		{
			continue;
		}

		float aZombieX = aZombie->mX;
		float aPlantX = thePlant->mX;
		float aDistance = aZombieX - aPlantX;
		if (aDistance < -20.0f || aDistance > static_cast<float>(theMaxDistance))
		{
			continue;
		}
		if (aBest == nullptr || aZombieX < aBestX)
		{
			aBest = aZombie;
			aBestX = aZombieX;
		}
	}
	return aBest;
}

// Q弹：正在唱歌的那只鱼，给「本列和左右两列」的植物加攻速与攻击力；
// 吃过白饭的 Q弹鱼会把增益扩大到全场 15 秒（900 帧）。
static bool IsQtanBuffed(Plant* thePlant)
{
	if (thePlant == nullptr || thePlant->mBoard == nullptr || thePlant->mPlantHealth <= 0)
	{
		return false;
	}
	if (sQtanFull > 0)
	{
		return true;
	}
	if (sQtanSinger == nullptr || sQtanSinger->mBoard != thePlant->mBoard)
	{
		return false;
	}
	if (sQtanSinger->mPlantHealth <= 0)
	{
		return false;
	}
	return std::abs(sQtanSinger->mPlantCol - thePlant->mPlantCol) <= 1;
}

// 被 Q弹激励时攻速提升（间隔缩短到 2/3，最少 1 帧）
static int32_t RateFor(Plant* thePlant, int32_t theTicks)
{
	if (IsQtanBuffed(thePlant))
	{
		return std::max<int32_t>(1, theTicks * 2 / 3);
	}
	return theTicks;
}

static int BuffedDamage(Plant* thePlant, int theBaseDamage)
{
	int aDamage = theBaseDamage;
	if (IsQtanBuffed(thePlant))
	{
		aDamage = (aDamage * 3) / 2;
	}
	return aDamage;
}

static void HitZombie(Plant* thePlant, Zombie* theZombie, int theBaseDamage)
{
	if (theZombie == nullptr)
	{
		return;
	}
	const int aDamage = BuffedDamage(thePlant, theBaseDamage);
	const int aBefore = theZombie->mBodyHealth + theZombie->mHelmHealth;
	theZombie->TakeDamage(aDamage, 0);
	const int aAfter = theZombie->mBodyHealth + theZombie->mHelmHealth;
	FishLog("[hit] seed=%d dmg=%d hp %d->%d", static_cast<int>(thePlant != nullptr ? thePlant->mSeedType : SeedType::SEED_NONE),
		aDamage, aBefore, aAfter);
}

static void UpdateBluefish(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishState == 1)
	{
		if (thePlant->mFishFrame >= 240)
		{
			SetState(thePlant, 0);
		}
		return;
	}

	if (thePlant->mFishAux % RateFor(thePlant, 90) != 0)
	{
		return;
	}

	Zombie* aZombie = FindZombieAhead(thePlant, 700);
	if (aZombie == nullptr)
	{
		return;
	}

	// 吃过大白饭：这一下炸出三个盆，同时砸本行最近的三只僵尸
	if (thePlant->mFishBuff > 0)
	{
		thePlant->mFishBuff = 0;
		int aHit = 0;
		Board* aBoard = thePlant->mBoard;
		for (Zombie* aTarget : aBoard->mZombies)
		{
			if (aTarget == nullptr || aTarget->mDead || aTarget->mRow != thePlant->mRow)
			{
				continue;
			}
			const float aDistance = aTarget->mX - thePlant->mX;
			if (aDistance < -20.0f || aDistance > 700.0f)
			{
				continue;
			}
			HitZombie(thePlant, aTarget, 100);
			thePlant->mApp->AddPvzpParticle(aTarget->mX + 20.0f, aTarget->mY + 40.0f,
				static_cast<int32_t>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_PUFFSHROOM_MUZZLE);
			if (++aHit >= 3)
			{
				break;
			}
		}
		FishLog("[bluefish] 3 pots hit=%d", aHit);
	}
	else
	{
		HitZombie(thePlant, aZombie, 100);
		thePlant->mApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, static_cast<int32_t>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_PUFFSHROOM_MUZZLE);
	}
	SetState(thePlant, 1);
}

static void FireGunBullet(Plant* thePlant)
{
	FishBullet aBullet;
	aBullet.mX = static_cast<float>(thePlant->mX) + 56.0f;
	aBullet.mY = static_cast<float>(thePlant->mY) + 34.0f;
	aBullet.mVX = 6.0f;
	aBullet.mDamage = 25;
	aBullet.mRow = thePlant->mRow;
	aBullet.mLife = 600;
	sBullets.push_back(aBullet);
	if (thePlant->mApp != nullptr)
	{
		thePlant->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
	}
	FishLog("[gunfish] fire row=%d bullets=%d", thePlant->mRow, static_cast<int>(sBullets.size()));
}

static void UpdateBullets(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	for (size_t i = 0; i < sBullets.size();)
	{
		FishBullet& aBullet = sBullets[i];
		aBullet.mX += aBullet.mVX;
		--aBullet.mLife;
		bool aRemove = aBullet.mLife <= 0 || aBullet.mX > 820.0f;
		if (!aRemove)
		{
			for (Zombie* aZombie : theBoard->mZombies)
			{
				if (aZombie == nullptr || aZombie->mDead || aZombie->mRow != aBullet.mRow)
				{
					continue;
				}
				Rect aRect = aZombie->GetZombieRect();
				if (aBullet.mX >= static_cast<float>(aRect.mX) &&
					aBullet.mX <= static_cast<float>(aRect.mX + aRect.mWidth))
				{
					const int aBefore = aZombie->mBodyHealth + aZombie->mHelmHealth;
					aZombie->TakeDamage(aBullet.mDamage, 0);
					// 子弹会击退僵尸一小段距离
					aZombie->mX += 14;
					FishLog("[gunfish] hit dmg=%d hp %d->%d", aBullet.mDamage, aBefore,
						aZombie->mBodyHealth + aZombie->mHelmHealth);
					aRemove = true;
					break;
				}
			}
		}
		if (aRemove)
		{
			sBullets.erase(sBullets.begin() + static_cast<long>(i));
			continue;
		}
		i++;
	}
}

static void UpdateGunfish(Plant* thePlant)
{
	thePlant->mFishAux++;

	// 低血糖昏睡：慢慢回血，可能被炸盆的钢盆砸醒，锤子也能缩短睡眠
	if (thePlant->mFishState == 3)
	{
		if (thePlant->mFishAux % 30 == 0 && thePlant->mPlantHealth < thePlant->mPlantMaxHealth)
		{
			thePlant->mPlantHealth = std::min(thePlant->mPlantMaxHealth, thePlant->mPlantHealth + 2);
		}
		if (thePlant->mFishTimer > 0)
		{
			thePlant->mFishTimer--;
			if (thePlant->mFishTimer % 240 == 0 && RandRangeInt(0, 3) == 0)
			{
				// 被钢盆砸醒：一段时间不睡 + 攻速提升
				thePlant->mFishPhase = 900;
				thePlant->mFishTimer = 0;
				SetState(thePlant, 0);
				FishLog("[gunfish] woken by pot alert=%d", thePlant->mFishPhase);
				return;
			}
		}
		if (thePlant->mFishTimer <= 0)
		{
			SetState(thePlant, 0);
		}
		return;
	}

	if (thePlant->mFishPhase > 0)
	{
		thePlant->mFishPhase--;
	}

	if (thePlant->mFishBuff > 0)
	{
		// 吃过大白饭：30 秒内低血糖不会犯困
		thePlant->mFishBuff--;
		thePlant->mFishTimer = 0;
	}
	else if (thePlant->mFishPhase <= 0)
	{
		thePlant->mFishTimer++;
		if (thePlant->mFishTimer > 900 && (thePlant->mFishAux % 200) == 0)
		{
			thePlant->mFishTimer = 600;
			SetState(thePlant, 3);
			FishLog("[gunfish] sleep");
			return;
		}
	}

	int32_t aInterval = 90;
	if (thePlant->mFishBuff > 0 || thePlant->mFishPhase > 0)
	{
		aInterval = 60;
	}
	if (thePlant->mFishAux % RateFor(thePlant, aInterval) != 0)
	{
		return;
	}

	Zombie* aZombie = FindZombieAhead(thePlant, 900);
	if (aZombie == nullptr)
	{
		return;
	}
	FireGunBullet(thePlant);
	SetState(thePlant, 1);
}

static void SpawnTokenAt(float theX, float theY, int32_t theValue)
{
	if (sTokens.size() >= cMaxTokens)
	{
		return;
	}
	TokenItem aItem;
	aItem.mX = theX;
	aItem.mY = theY;
	aItem.mLife = cTokenLife;
	aItem.mValue = theValue;
	sTokens.push_back(aItem);
	FishLog("[token] spawn at %d,%d value=%d", static_cast<int>(theX), static_cast<int>(theY), theValue);
}

// 干饭鱼：吸走周围 3*3 格范围内的 Token，存进自己的储备（上限 300）
static void AbsorbTokens(Plant* thePlant)
{
	if (thePlant == nullptr || sTokens.empty())
	{
		return;
	}
	const float aPlantX = static_cast<float>(thePlant->mX) + 40.0f;
	const float aPlantY = static_cast<float>(thePlant->mY) + 40.0f;
	for (size_t i = 0; i < sTokens.size();)
	{
		const float aDX = sTokens[i].mX - aPlantX;
		const float aDY = sTokens[i].mY - aPlantY;
		if (aDX * aDX + aDY * aDY <= 130.0f * 130.0f)
		{
			thePlant->mFishToken = std::min<int32_t>(300, thePlant->mFishToken + sTokens[i].mValue * 5);
			sTokens.erase(sTokens.begin() + static_cast<long>(i));
			FishLog("[token] absorbed total=%d", thePlant->mFishToken);
			continue;
		}
		i++;
	}
}

static void UpdateTokenfish(Plant* thePlant)
{
	thePlant->mFishAux++;

	Zombie* aZombie = FindZombieAhead(thePlant, 100);
	if (aZombie == nullptr)
	{
		return;
	}

	if (thePlant->mFishAux % RateFor(thePlant, 30) != 0)
	{
		return;
	}

	if (aZombie->mFishToken < 0)
	{
		// 第一次被榨：按有没有防具定额度（本体 60，带盆 / 盾 120）
		const bool aHasArmor = aZombie->mHelmHealth > 0 || aZombie->mShieldHealth > 0;
		aZombie->mFishToken = aHasArmor ? 120 : 60;
	}

	// 僵尸的 token 被榨干了就直接揍它
	if (aZombie->mFishToken <= 0)
	{
		HitZombie(thePlant, aZombie, 20);
		return;
	}

	aZombie->mFishToken--;
	// 产 Token：僵尸本体产量高，防具产量中等
	const bool aArmor = aZombie->mHelmHealth > 0 || aZombie->mShieldHealth > 0;
	SpawnTokenAt(aZombie->mX + 24.0f, aZombie->mY + 46.0f, aArmor ? 1 : 2);
	SetState(thePlant, 1);
	FishLog("[token] drain left=%d armor=%d", aZombie->mFishToken, aArmor ? 1 : 0);
}

static void UpdateQtanfish(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (sQtanSinger == thePlant && thePlant->mFishState != 0)
	{
		SetState(thePlant, 0);
	}
	if (thePlant->mFishAux % RateFor(thePlant, 150) != 0)
	{
		return;
	}
	// 唱歌时会给本行最近的僵尸来一发「音符」
	if (sQtanSinger != thePlant && sQtanFull <= 0)
	{
		return;
	}
	Zombie* aZombie = FindZombieAhead(thePlant, 500);
	if (aZombie == nullptr)
	{
		return;
	}
	HitZombie(thePlant, aZombie, 15);
}

// GPT 画师产卡：优先把种子栏里第一个可用槽换成一张卡；
// 淌口水（奇怪状态）时给一张随机的其他鱼卡。
static bool GiveCardToBank(Plant* thePlant, bool theWeird)
{
	if (thePlant == nullptr || thePlant->mBoard == nullptr || thePlant->mBoard->mSeedBank == nullptr)
	{
		return false;
	}
	SeedBank* aBank = thePlant->mBoard->mSeedBank.get();
	if (aBank->mNumPackets <= 0)
	{
		return false;
	}
	const SeedType aType = theWeird
		? cFishExtraCards[RandRangeInt(0, cFishExtraCount - 1)]
		: SeedType::SEED_BLUEFISH;
	for (int i = 0; i < aBank->mNumPackets; i++)
	{
		SeedPacket& aPacket = aBank->mSeedPackets[i];
		if (aPacket.mPacketType == aType && !aPacket.mRefreshing)
		{
			continue;
		}
		aPacket.SetPacketType(aType, SeedType::SEED_NONE);
		aPacket.mRefreshing = false;
		aPacket.mRefreshCounter = 0;
		FishLog("[gpt-card] slot=%d weird=%d type=%d", i, theWeird ? 1 : 0, static_cast<int>(aType));
		return true;
	}
	return false;
}

static void UpdateGptfish(Plant* thePlant)
{
	// mFishTimer：下一次产卡的倒计时（15-40 秒）；mFishAux：已经产出的张数
	if (thePlant->mFishTimer <= 0)
	{
		thePlant->mFishTimer = RandRangeInt(900, 2400);
	}
	if (--thePlant->mFishTimer > 0)
	{
		return;
	}
	thePlant->mFishTimer = RandRangeInt(900, 2400);

	const bool aWeird = thePlant->mFishAux >= 3;
	SetState(thePlant, aWeird ? 3 : 2);
	GiveCardToBank(thePlant, aWeird);
	thePlant->mFishAux++;
	if (thePlant->mFishAux >= 6)
	{
		// 再产出 3 张奇怪的卡后恢复正常，额度重置
		thePlant->mFishAux = 0;
		SetState(thePlant, 0);
		FishLog("[gpt-card] reset");
	}
}

static Plant* FindNeighborPlant(Plant* thePlant, SeedType theSeedType, int theMaxDistance)
{
	if (thePlant == nullptr || thePlant->mBoard == nullptr)
	{
		return nullptr;
	}
	Plant* aBest = nullptr;
	float aBestDistance = static_cast<float>(theMaxDistance);
	for (Plant* aPlant : thePlant->mBoard->mPlants)
	{
		if (aPlant == nullptr || aPlant == thePlant || aPlant->mSeedType != theSeedType ||
			aPlant->mPlantHealth <= 0)
		{
			continue;
		}
		const float aDistance = std::abs(static_cast<float>(aPlant->mX - thePlant->mX));
		if (aDistance <= aBestDistance)
		{
			aBest = aPlant;
			aBestDistance = aDistance;
		}
	}
	return aBest;
}

static void UpdateEatrice(Plant* thePlant)
{
	thePlant->mFishAux++;

	// 吸取周围 3*3 格范围内的 Token
	if (thePlant->mFishAux % 15 == 0)
	{
		AbsorbTokens(thePlant);
	}

	if (thePlant->mFishAux % RateFor(thePlant, 45) != 0)
	{
		return;
	}

	// 每隔一段时间消耗 25 Token，吐出 100 鲸元
	if (thePlant->mFishToken >= 25 && thePlant->mBoard != nullptr)
	{
		thePlant->mFishToken -= 25;
		AddYuan(thePlant->mBoard, 100);
		FishLog("[eatrice] 100 yuan left=%d", thePlant->mFishToken);
	}

	// 保护阳光：揍靠近的僵尸
	Zombie* aZombie = FindZombieAhead(thePlant, 250);
	if (aZombie == nullptr)
	{
		return;
	}
	HitZombie(thePlant, aZombie, 10);
}

static void UpdateUsersunflower(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 400 == 0)
	{
		SetState(thePlant, thePlant->mFishState == 0 ? 1 : 0);
	}
	// 用户与向日葵：每 1500 帧产 25 阳光，有几率额外爆出金币
	if (thePlant->mFishAux % 1500 == 0 && thePlant->mBoard != nullptr)
	{
		thePlant->mBoard->mSunMoney += 25;
		if (RandRangeInt(0, 5) == 0)
		{
			AddYuan(thePlant->mBoard, 25);
			FishLog("[sunflower] coin +25");
		}
		else
		{
			AddYuan(thePlant->mBoard, 1);
		}
	}
}

static void UpdateClaude(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % RateFor(thePlant, 600) != 0)
	{
		return;
	}
	// 压榨用户两次（20 / 100 元），然后把用户踢飞，生成 200 元和 150 阳光
	Plant* aUser = FindNeighborPlant(thePlant, SeedType::SEED_USERSUNFLOWER, 90);
	if (aUser != nullptr && thePlant->mBoard != nullptr)
	{
		if (thePlant->mFishPhase == 0)
		{
			AddYuan(thePlant->mBoard, 20);
			thePlant->mFishPhase = 1;
			FishLog("[claude] squeeze 20");
		}
		else if (thePlant->mFishPhase == 1)
		{
			AddYuan(thePlant->mBoard, 100);
			thePlant->mFishPhase = 2;
			FishLog("[claude] squeeze 100");
		}
		else
		{
			AddYuan(thePlant->mBoard, 200);
			thePlant->mBoard->mSunMoney += 150;
			aUser->mPlantHealth = 0;
			thePlant->mFishPhase = 0;
			thePlant->mApp->PlayFoley(FoleyType::FOLEY_BONK);
			FishLog("[claude] kick user +200 yuan +150 sun");
		}
		return;
	}
	Zombie* aZombie = FindZombieAhead(thePlant, 450);
	if (aZombie == nullptr)
	{
		return;
	}
	HitZombie(thePlant, aZombie, 40);
}

static void UpdateRicecooker(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 600 == 0)
	{
		SetState(thePlant, thePlant->mFishState == 0 ? 1 : 0);
	}
	// 电饭煲：每 900 帧产 1 碗大白饭（上限 5 碗）
	if (thePlant->mFishAux % 900 == 0 && thePlant->mBoard != nullptr)
	{
		if (thePlant->mBoard->mFishRice < 5)
		{
			AddRice(thePlant->mBoard, 1);
			thePlant->mApp->PlayFoley(FoleyType::FOLEY_CHIME);
			FishLog("[rice] +1 total=%d", thePlant->mBoard->mFishRice);
		}
	}
}

// ---------------------------------------------------------------------------
// Q弹大肥鱼曲库：读 <资源目录>/music/qtan 下的音频，交给引擎的 MusicInterface 播
// ---------------------------------------------------------------------------
static constexpr int cQtanSongId = 9100;

static std::vector<std::string>	sQtanTracks;
static int32_t					sQtanIndex = -1;
static bool						sQtanScanned = false;

static std::string LowerExt(const std::filesystem::path& thePath)
{
	std::string anExt = thePath.extension().string();
	if (!anExt.empty() && anExt[0] == '.')
	{
		anExt = anExt.substr(1);
	}
	std::transform(anExt.begin(), anExt.end(), anExt.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return anExt;
}

static void QtanScan()
{
	if (sQtanScanned)
	{
		return;
	}
	sQtanScanned = true;

	std::error_code anError;
	std::filesystem::path aDir = std::filesystem::path(gSexyAppBase->mResourceDir) / "music" / "qtan";
	if (!std::filesystem::is_directory(aDir, anError))
	{
		FishLog("[qtan] no dir");
		return;
	}

	for (const auto& anEntry : std::filesystem::directory_iterator(aDir, anError))
	{
		if (!anEntry.is_regular_file())
		{
			continue;
		}
		const std::string anExt = LowerExt(anEntry.path());
		if (anExt == "mp3" || anExt == "ogg" || anExt == "wav" || anExt == "flac")
		{
			sQtanTracks.push_back(anEntry.path().string());
		}
	}

	std::sort(sQtanTracks.begin(), sQtanTracks.end());
	FishLog("[qtan] found %d tracks", static_cast<int>(sQtanTracks.size()));
}

static std::string QtanTrackName()
{
	if (sQtanIndex < 0 || sQtanIndex >= static_cast<int32_t>(sQtanTracks.size()))
	{
		return std::string();
	}
	return std::filesystem::path(sQtanTracks[sQtanIndex]).stem().string();
}

static bool QtanPlay(int theIndex)
{
	QtanScan();
	const int32_t aCount = static_cast<int32_t>(sQtanTracks.size());
	if (aCount <= 0)
	{
		return false;
	}

	sQtanIndex = ((theIndex % aCount) + aCount) % aCount;

	Sexy::MusicInterface* aMusic = gSexyAppBase->mMusicInterface.get();
	if (aMusic == nullptr)
	{
		return false;
	}

	aMusic->StopMusic(cQtanSongId);
	aMusic->UnloadMusic(cQtanSongId);

	std::ifstream aFile(sQtanTracks[sQtanIndex], std::ios::binary);
	if (!aFile)
	{
		FishLog("[qtan] open failed");
		return false;
	}

	std::vector<char> aData((std::istreambuf_iterator<char>(aFile)), std::istreambuf_iterator<char>());
	if (aData.empty())
	{
		return false;
	}

	const std::string anExt = LowerExt(sQtanTracks[sQtanIndex]);
	bool aLoaded = aMusic->LoadMusicFromMemory(cQtanSongId, aData.data(), aData.size(), anExt);
	if (!aLoaded)
	{
		// 内存解码失败（例如混音器没建起来 / 缺 mp3 解码器）时退回按路径加载
		FishLog("[qtan] memory decode failed ext=%s, try path", anExt.c_str());
		aLoaded = aMusic->LoadMusic(cQtanSongId, sQtanTracks[sQtanIndex]);
	}
	if (!aLoaded)
	{
		FishLog("[qtan] load failed ext=%s", anExt.c_str());
		return false;
	}

	aMusic->SetSongVolume(cQtanSongId, 0.85);
	aMusic->PlayMusic(cQtanSongId);
	FishLog("[qtan] playing track %d", sQtanIndex);
	return true;
}

static bool QtanToggle(Plant* thePlant)
{
	QtanScan();
	Sexy::MusicInterface* aMusic = gSexyAppBase->mMusicInterface.get();

	// 场上只能同时有一只 Q弹大肥鱼唱歌
	if (sQtanSinger != nullptr && sQtanSinger != thePlant)
	{
		FishLog("[qtan] another singer, switch");
	}

	if (aMusic == nullptr || sQtanTracks.empty())
	{
		// 曲库为空也能 Q弹：增益照常，只是不放歌
		if (sQtanSinger == thePlant)
		{
			sQtanSinger = nullptr;
			FishLog("[qtan] silent stop");
		}
		else
		{
			sQtanSinger = thePlant;
			FishLog("[qtan] silent start");
		}
		return true;
	}

	if (sQtanSinger == thePlant)
	{
		aMusic->PauseMusic(cQtanSongId);
		sQtanSinger = nullptr;
		FishLog("[qtan] pause");
		return true;
	}

	sQtanSinger = thePlant;
	if (sQtanIndex < 0)
	{
		return QtanPlay(0) || true;
	}

	aMusic->ResumeMusic(cQtanSongId);
	FishLog("[qtan] resume");
	return true;
}

static bool QtanNext(Plant* thePlant)
{
	QtanScan();
	sQtanSinger = thePlant;
	if (sQtanTracks.empty())
	{
		return false;
	}
	return QtanPlay(sQtanIndex + 1);
}

// ---------------------------------------------------------------------------
// 存档：鲸元总数写进资源目录下的 fishmod.save
// ---------------------------------------------------------------------------
static std::string ProfilePath()
{
	return (std::filesystem::path(gSexyAppBase->mResourceDir) / "fishmod.save").string();
}

static void SaveProfile(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	std::ofstream aFile(ProfilePath(), std::ios::trunc);
	if (!aFile)
	{
		return;
	}
	aFile << theBoard->mFishYuanTotal << "\n";
}

static int32_t LoadProfileYuanTotal()
{
	std::ifstream aFile(ProfilePath());
	int32_t aValue = 0;
	if (aFile >> aValue)
	{
		return std::max(0, aValue);
	}
	return 0;
}

}  // namespace

bool IsModSeed(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex);
}

bool IsFishPlant(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) && theSeedType != SeedType::SEED_RICECOOKER && theSeedType != SeedType::SEED_RICE;
}

bool IsRiceSeed(SeedType theSeedType)
{
	return theSeedType == SeedType::SEED_RICE;
}

bool IsRiceCooker(SeedType theSeedType)
{
	return theSeedType == SeedType::SEED_RICECOOKER;
}

std::string GetName(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	if (!ValidIndex(aIndex))
	{
		return std::string();
	}
	return std::string(DescOf(aIndex).theName);
}

std::string GetToolTip(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	if (!ValidIndex(aIndex))
	{
		return std::string();
	}
	return std::string(DescOf(aIndex).theToolTip);
}

int GetHealth(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theHealth : 300;
}

int GetCost(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theCost : 100;
}

int GetRefreshTime(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theRefreshTime : 750;
}

int GetSubclass(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theSubclass : 0;
}

void PlantInit(Plant* thePlant)
{
	if (thePlant == nullptr || !IsModSeed(thePlant->mSeedType))
	{
		return;
	}

	thePlant->mFishState = 0;
	thePlant->mFishTick = 0;
	thePlant->mFishFrame = 0;
	thePlant->mFishAux = 0;
	thePlant->mFishAux2 = 0;
	thePlant->mFishBuff = 0;
	thePlant->mFishToken = 0;
	thePlant->mFishTimer = 0;
	thePlant->mFishPhase = 0;

	if (thePlant->mSeedType == SeedType::SEED_BLUEFISH && RandRangeInt(0, 3) == 0)
	{
		// 戴钢盆：加血（视觉上后续用 steelpot.png 叠加）
		thePlant->mPlantHealth += 300;
		thePlant->mPlantMaxHealth += 300;
		thePlant->mFishAux2 = 1;
	}

	FishLog("[init] seed=%d hp=%d max=%d", (int)thePlant->mSeedType, thePlant->mPlantHealth, thePlant->mPlantMaxHealth);
}

void Update(Plant* thePlant)
{
	if (thePlant == nullptr || !IsModSeed(thePlant->mSeedType))
	{
		return;
	}

	AdvanceAnimation(thePlant);

	if (thePlant->mFishBuff > 0)
	{
		thePlant->mFishBuff--;
	}

	switch (thePlant->mSeedType)
	{
	case SeedType::SEED_BLUEFISH:
		UpdateBluefish(thePlant);
		break;
	case SeedType::SEED_GUNFISH:
		UpdateGunfish(thePlant);
		break;
	case SeedType::SEED_TOKENFISH:
		UpdateTokenfish(thePlant);
		break;
	case SeedType::SEED_QTANFISH:
		UpdateQtanfish(thePlant);
		break;
	case SeedType::SEED_GPTFISH:
		UpdateGptfish(thePlant);
		break;
	case SeedType::SEED_EATRICEFISH:
		UpdateEatrice(thePlant);
		break;
	case SeedType::SEED_USERSUNFLOWER:
		UpdateUsersunflower(thePlant);
		break;
	case SeedType::SEED_CLAUDE:
		UpdateClaude(thePlant);
		break;
	case SeedType::SEED_RICECOOKER:
		UpdateRicecooker(thePlant);
		break;
	default:
		break;
	}
}

// 每种鱼首帧美术在画布里的底部像素行（离线量出来的 alpha 包围盒底），
// 用它当锚点：画布顶部 = 格子底(80) - 底部像素行，鱼脚就落在格子里。
static float ArtBottom(SeedType theSeedType)
{
	switch (theSeedType)
	{
	case SeedType::SEED_BLUEFISH: return 120.0f;
	case SeedType::SEED_GUNFISH: return 117.0f;
	case SeedType::SEED_TOKENFISH: return 121.0f;
	case SeedType::SEED_QTANFISH: return 133.0f;
	case SeedType::SEED_GPTFISH: return 134.0f;
	case SeedType::SEED_EATRICEFISH: return 56.0f;
	case SeedType::SEED_USERSUNFLOWER: return 41.0f;
	case SeedType::SEED_CLAUDE: return 125.0f;
	case SeedType::SEED_RICECOOKER: return 116.0f;
	case SeedType::SEED_RICE: return 96.0f;
	default: return 0.0f;
	}
}

void Draw(Plant* thePlant, Graphics* g)
{
	if (thePlant == nullptr || g == nullptr || !IsModSeed(thePlant->mSeedType))
	{
		return;
	}

	Image* aImage = CurrentFrame(thePlant);
	if (aImage == nullptr)
	{
		FishLog("[draw-null] seed=%d state=%d frame=%d", (int)thePlant->mSeedType, thePlant->mFishState, thePlant->mFishFrame);
		return;
	}

	float aBottom = ArtBottom(thePlant->mSeedType);
	if (aBottom <= 0.0f)
	{
		aBottom = static_cast<float>(aImage->mHeight);
	}
	float aPosX = 40.0f - aImage->mWidth * 0.5f;
	float aPosY = 80.0f - aBottom;

	// Q弹大肥鱼：踩点小跳，画面上更活泼
	if (thePlant->mSeedType == SeedType::SEED_QTANFISH)
	{
		const int32_t aPhase = thePlant->mFishTick % 40;
		const int32_t aLift = aPhase < 20 ? aPhase / 5 : (40 - aPhase) / 5;
		aPosY -= static_cast<float>(aLift) * 2.0f;
	}

	g->DrawImageF(aImage, aPosX, aPosY);

	// 打枪蓝色大肥鱼：枪是独立的贴图，底边对齐画布底部
	if (thePlant->mSeedType == SeedType::SEED_GUNFISH)
	{
		Image* aGun = sGunImage;
		if (aGun == nullptr)
		{
			bool aIsNew = false;
			sGunImage = gSexyAppBase->GetSharedImage("images\\gptfish\\gpt_gun.png", "", &aIsNew);
			aGun = sGunImage;
		}
		if (aGun != nullptr)
		{
			g->DrawImageF(aGun, aPosX, aPosY - 17.0f);
		}
	}

	// 戴钢盆的蓝色大肥鱼：头顶多一层钢盆
	if (thePlant->mSeedType == SeedType::SEED_BLUEFISH && thePlant->mFishAux2 == 1)
	{
		Image* aPot = sSteelPot;
		if (aPot == nullptr)
		{
			bool aIsNew = false;
			sSteelPot = gSexyAppBase->GetSharedImage("images\\bluefish\\steelpot.png", "", &aIsNew);
			aPot = sSteelPot;
		}
		if (aPot != nullptr)
		{
			g->DrawImageF(aPot, aPosX + aImage->mWidth * 0.5f - aPot->mWidth * 0.5f, aPosY - 30.0f);
		}
	}
}

// 卡牌图标：各鱼帧的画布尺寸与透明留白差别很大，按「可见像素包围盒」缩放对齐，
// 否则会一大一小、上下错位。数据来自 tools\fish_frame_bbox.py 实测的 alpha bbox。
struct IconCrop
{
	SeedType mSeed;
	int32_t  mCanvasW;
	int32_t  mCanvasH;
	int32_t  mBoxX;
	int32_t  mBoxY;
	int32_t  mBoxW;
	int32_t  mBoxH;
};

static const IconCrop kIconCrops[] =
{
	{ SeedType::SEED_BLUEFISH,      89, 120,  0,  0,  89, 120 },
	{ SeedType::SEED_GUNFISH,      134, 134, 17, 65, 109,  52 },
	{ SeedType::SEED_TOKENFISH,    134, 134, 23, 10,  86, 111 },
	{ SeedType::SEED_QTANFISH,     134, 134,  9,  1, 111, 132 },
	{ SeedType::SEED_GPTFISH,      134, 134,  9,  4, 125, 130 },
	{ SeedType::SEED_CLAUDE,       134, 134, 21, 12,  91, 113 },
	{ SeedType::SEED_EATRICEFISH,   60,  56,  2,  3,  58,  53 },
	{ SeedType::SEED_USERSUNFLOWER, 60,  41,  0,  0,  59,  41 },
	{ SeedType::SEED_RICECOOKER,    96,  96,  0,  1,  96,  95 },
};

static const IconCrop* FindIconCrop(SeedType theSeedType)
{
	for (const IconCrop& aCrop : kIconCrops)
	{
		if (aCrop.mSeed == theSeedType)
		{
			return &aCrop;
		}
	}
	return nullptr;
}

void DrawSeedIcon(Graphics* g, SeedType theSeedType, float thePosX, float thePosY)
{
	if (g == nullptr || !IsModSeed(theSeedType))
	{
		return;
	}

	Image* aImage = LoadFrame(theSeedType, 0, 0);
	if (aImage == nullptr)
	{
		return;
	}

	const int32_t aCenterX = static_cast<int32_t>(thePosX) + 35;
	const int32_t aCenterY = static_cast<int32_t>(thePosY) + 40;

	const IconCrop* aCrop = FindIconCrop(theSeedType);
	if (aCrop != nullptr && aCrop->mBoxW > 0 && aCrop->mBoxH > 0 && aImage->mWidth > 0 && aImage->mHeight > 0)
	{
		// 以可见像素为准缩放到 46，再把可见包围盒的中心对齐到卡槽中心
		const float aScale = 46.0f / static_cast<float>(std::max(aCrop->mBoxW, aCrop->mBoxH));
		const int32_t aDrawW = static_cast<int32_t>(aImage->mWidth * aScale + 0.5f);
		const int32_t aDrawH = static_cast<int32_t>(aImage->mHeight * aScale + 0.5f);
		const int32_t aBoxCenterX = static_cast<int32_t>((aCrop->mBoxX + aCrop->mBoxW / 2) * aScale);
		const int32_t aBoxCenterY = static_cast<int32_t>((aCrop->mBoxY + aCrop->mBoxH / 2) * aScale);
		g->DrawImage(aImage, aCenterX - aBoxCenterX, aCenterY - aBoxCenterY, aDrawW, aDrawH);
		return;
	}

	// 兜底：没量过包围盒的图按画布缩放
	const float aScale = 46.0f / static_cast<float>(std::max(aImage->mWidth, aImage->mHeight));
	const int32_t aWidth = static_cast<int32_t>(aImage->mWidth * aScale + 0.5f);
	const int32_t aHeight = static_cast<int32_t>(aImage->mHeight * aScale + 0.5f);
	g->DrawImage(aImage, aCenterX - aWidth / 2, aCenterY - aHeight / 2, aWidth, aHeight);
}

void AddYuan(Board* theBoard, int theAmount)
{
	if (theBoard == nullptr || theAmount <= 0)
	{
		return;
	}
	theBoard->mFishYuan += theAmount;
	theBoard->mFishYuanTotal += theAmount;
	SaveProfile(theBoard);
}

bool SpendYuan(Board* theBoard, int theAmount)
{
	if (theBoard == nullptr || theAmount <= 0 || theBoard->mFishYuan < theAmount)
	{
		return false;
	}
	theBoard->mFishYuan -= theAmount;
	return true;
}

void AddRice(Board* theBoard, int theAmount)
{
	if (theBoard == nullptr || theAmount <= 0)
	{
		return;
	}
	theBoard->mFishRice += theAmount;
}

bool TryUseRice(Board* theBoard)
{
	if (theBoard == nullptr || theBoard->mFishRice <= 0)
	{
		return false;
	}
	theBoard->mFishRice--;
	return true;
}

void StockFishCards(Board* theBoard)
{
	if (theBoard == nullptr || theBoard->mSeedBank == nullptr)
	{
		return;
	}
	if (sStockedBoard == theBoard || theBoard->HasConveyorBeltSeedBank())
	{
		return;
	}
	SeedBank* aBank = theBoard->mSeedBank.get();
	const int32_t aCount = std::min<int32_t>(cFishStartCount, aBank->mNumPackets);
	if (aCount <= 0)
	{
		// 种子栏还没装好卡包，下一帧再看，别把「已经补过」的标记提前打上
		return;
	}
	sStockedBoard = theBoard;
	for (int32_t i = 0; i < aCount; i++)
	{
		SeedPacket& aPacket = aBank->mSeedPackets[aBank->mNumPackets - 1 - i];
		aPacket.SetPacketType(cFishStartCards[cFishStartCount - 1 - i], SeedType::SEED_NONE);
	}
	FishLog("[stock] packets=%d replaced=%d", static_cast<int>(aBank->mNumPackets), static_cast<int>(aCount));
}

bool GiveFishCard(Board* theBoard)
{
	if (theBoard == nullptr || theBoard->mSeedBank == nullptr || theBoard->mSeedBank->mNumPackets <= 0)
	{
		return false;
	}
	if (!SpendYuan(theBoard, 50))
	{
		return false;
	}
	SeedBank* aBank = theBoard->mSeedBank.get();
	SeedPacket& aPacket = aBank->mSeedPackets[aBank->mNumPackets - 1];
	aPacket.SetPacketType(cFishExtraCards[sFishCardCycle % cFishExtraCount], SeedType::SEED_NONE);
	sFishCardCycle++;
	FishLog("[card] gave %d", static_cast<int>(aPacket.mPacketType));
	return true;
}

void OnRicePlanted(Plant* theTargetPlant)
{
	if (theTargetPlant == nullptr || !IsModSeed(theTargetPlant->mSeedType))
	{
		return;
	}

	if (theTargetPlant->mBoard != nullptr)
	{
		// 有储备大白饭就优先消耗储备，把种饭花的 25 阳光退回去
		if (TryUseRice(theTargetPlant->mBoard))
		{
			theTargetPlant->mBoard->mSunMoney += 25;
		}
	}

	// 每种鱼吃大白饭的效果都不一样（照 LawnStrings 的文案来）
	switch (theTargetPlant->mSeedType)
	{
	case SeedType::SEED_BLUEFISH:
		theTargetPlant->mFishBuff = 1;		// 下次攻击炸出三个盆
		break;
	case SeedType::SEED_GUNFISH:
		theTargetPlant->mFishBuff = 1800;	// 低血糖治好，30s 内不犯困、射速提升
		theTargetPlant->mFishTimer = 0;
		theTargetPlant->mFishPhase = 0;
		if (theTargetPlant->mFishState == 3)
		{
			SetState(theTargetPlant, 0);
		}
		break;
	case SeedType::SEED_TOKENFISH:
		theTargetPlant->mFishBuff = 300;	// 鲸鲸无敌，免疫啃食 5s
		break;
	case SeedType::SEED_QTANFISH:
		sQtanFull = 900;					// 全场一起 Q弹 15 秒
		break;
	case SeedType::SEED_GPTFISH:
		theTargetPlant->mFishAux = 3;		// 直接进入淌口水状态
		SetState(theTargetPlant, 3);
		break;
	case SeedType::SEED_EATRICEFISH:
		theTargetPlant->mFishToken = std::min<int32_t>(300, theTargetPlant->mFishToken + 50);
		break;
	case SeedType::SEED_USERSUNFLOWER:
		if (theTargetPlant->mBoard != nullptr)
		{
			theTargetPlant->mBoard->mSunMoney += 50;
		}
		break;
	case SeedType::SEED_CLAUDE:
		if (theTargetPlant->mBoard != nullptr)
		{
			AddYuan(theTargetPlant->mBoard, 100);
		}
		break;
	case SeedType::SEED_RICECOOKER:
		if (theTargetPlant->mBoard != nullptr)
		{
			AddRice(theTargetPlant->mBoard, 1);
		}
		break;
	default:
		break;
	}

	FishLog("[rice-buff] seed=%d token=%d hp=%d", static_cast<int>(theTargetPlant->mSeedType),
		theTargetPlant->mFishToken, theTargetPlant->mPlantHealth);
}

// ------------------------------------------------------------------ 迷你游戏
// 右上角折叠菜单：平时只占一个小按钮，点开才展开竖直面板，避免挡住草地右侧的种植点击
static constexpr int cMenuBtnX = 752;
static constexpr int cMenuBtnY = 34;
static constexpr int cMenuBtnW = 44;
static constexpr int cMenuBtnH = 40;

static constexpr int cMenuPanelX = 556;
static constexpr int cMenuPanelY = 72;
static constexpr int cMenuPanelW = 120;
static constexpr int cMenuPanelH = 232;

static constexpr int cKickBtnX = 560;
static constexpr int cKickBtnY = 160;
static constexpr int cKickBtnW = 112;
static constexpr int cKickBtnH = 40;

static constexpr int cCoinBtnX = 560;
static constexpr int cCoinBtnY = 204;
static constexpr int cCoinBtnW = 112;
static constexpr int cCoinBtnH = 40;

static constexpr int cFishBtnX = 560;
static constexpr int cFishBtnY = 248;
static constexpr int cFishBtnW = 112;
static constexpr int cFishBtnH = 40;

static bool sHudOpen = false;

static constexpr int cKickBarW = 160;
static constexpr int cKickBarH = 14;
static constexpr int cKickBarX = 300;
static constexpr int cKickBarY = 470;

static SharedImageRef sPowerBarImage;
static SharedImageRef sDialImage;

static Plant* FindClaude(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return nullptr;
	}
	for (Plant* aPlant : theBoard->mPlants)
	{
		if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_CLAUDE && aPlant->mPlantHealth > 0)
		{
			return aPlant;
		}
	}
	return nullptr;
}

static Image* BallImage()
{
	Image* aImage = sBallImage;
	if (aImage == nullptr)
	{
		bool aIsNew = false;
		sBallImage = gSexyAppBase->GetSharedImage("images\\ProjectileSnowPea.png", "", &aIsNew);
		aImage = sBallImage;
	}
	return aImage;
}

static Image* CoinImage()
{
	Image* aImage = sCoinImage;
	if (aImage == nullptr)
	{
		bool aIsNew = false;
		sCoinImage = gSexyAppBase->GetSharedImage("images\\tokenhui\\sun_purple.png", "", &aIsNew);
		aImage = sCoinImage;
	}
	return aImage;
}

static int32_t KickPower()
{
	const int32_t aCycle = sKickPhase % 80;
	const int32_t aHalf = aCycle < 40 ? aCycle : 80 - aCycle;
	return 20 + aHalf * 2;
}

static void StartKick(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	if (FindClaude(theBoard) == nullptr)
	{
		sKickHint = 180;
		theBoard->mApp->PlayFoley(FoleyType::FOLEY_BONK);
		return;
	}
	sKickAiming = true;
	sKickPhase = 0;
	theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
}

static void FireKick(Board* theBoard)
{
	Plant* aClaude = FindClaude(theBoard);
	sKickAiming = false;
	if (aClaude == nullptr)
	{
		return;
	}
	const int32_t aPower = KickPower();
	KickBall aBall;
	aBall.mX = aClaude->mX + 30.0f;
	aBall.mY = aClaude->mY + 30.0f;
	aBall.mVX = 3.0f + static_cast<float>(aPower) * 0.06f;
	aBall.mDamage = 40 + aPower * 4;
	aBall.mLife = 420;
	sBalls.push_back(aBall);
	theBoard->mApp->PlayFoley(FoleyType::FOLEY_BONK);
	FishLog("[kick] power=%d dmg=%d", static_cast<int>(aPower), static_cast<int>(aBall.mDamage));
}

static void UpdateBalls(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	for (size_t i = 0; i < sBalls.size();)
	{
		KickBall& aBall = sBalls[i];
		aBall.mX += aBall.mVX;
		--aBall.mLife;
		bool aRemove = aBall.mLife <= 0 || aBall.mX > 820.0f;

		if (!aRemove)
		{
			for (Zombie* aZombie : theBoard->mZombies)
			{
				if (aZombie == nullptr || aZombie->mDead)
				{
					continue;
				}
				Rect aRect = aZombie->GetZombieRect();
				if (aBall.mX >= static_cast<float>(aRect.mX) &&
					aBall.mX <= static_cast<float>(aRect.mX + aRect.mWidth) &&
					aBall.mY >= static_cast<float>(aRect.mY) - 20.0f &&
					aBall.mY <= static_cast<float>(aRect.mY + aRect.mHeight) + 20.0f)
				{
					aZombie->TakeDamage(aBall.mDamage, 0);
					sKickHits++;
					AddYuan(theBoard, 1);
					if (sKickHits % 5 == 0)
					{
						AddYuan(theBoard, 25);
						theBoard->mApp->PlayFoley(FoleyType::FOLEY_CHIME);
					}
					FishLog("[kick] hit zombie dmg=%d hits=%d", static_cast<int>(aBall.mDamage),
						static_cast<int>(sKickHits));
					aRemove = true;
					break;
				}
			}
		}

		if (aRemove)
		{
			sBalls.erase(sBalls.begin() + static_cast<long>(i));
			continue;
		}
		i++;
	}
}

static void StartCoinGame(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	sCoins.clear();
	sCoinTime = cCoinGameFrames;
	sCoinScore = 0;
	sCoinResult.clear();
	sCoinResultLife = 0;
	theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
	FishLog("[coin] start");
}

static void SpawnCoin(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	CoinDrop aCoin;
	aCoin.mX = static_cast<float>(RandRangeInt(60, 740));
	aCoin.mY = 70.0f;
	aCoin.mVY = 0.6f + static_cast<float>(RandRangeInt(0, 80)) * 0.01f;
	aCoin.mLife = 900;
	// 面额：小币 10、大币 25、金币 50（金币少见）
	const int32_t aRoll = RandRangeInt(0, 99);
	aCoin.mValue = aRoll < 10 ? 50 : (aRoll < 40 ? 25 : 10);
	sCoins.push_back(aCoin);
}

static void UpdateCoins(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	if (sCoinTime > 0)
	{
		--sCoinTime;
		if (sCoinTime % 30 == 0 && static_cast<int>(sCoins.size()) < 16)
		{
			SpawnCoin(theBoard);
		}
		if (sCoinTime == 0)
		{
			sCoinResult = std::format("时间到，本轮赚到 {} 鲸币", sCoinScore);
			sCoinResultLife = 240;
			theBoard->mApp->PlayFoley(FoleyType::FOLEY_CHIME);
			FishLog("[coin] end score=%d", static_cast<int>(sCoinScore));
		}
	}
	if (sCoinResultLife > 0)
	{
		--sCoinResultLife;
	}

	for (size_t i = 0; i < sCoins.size();)
	{
		CoinDrop& aCoin = sCoins[i];
		aCoin.mY += aCoin.mVY;
		--aCoin.mLife;
		if (aCoin.mLife <= 0 || aCoin.mY > 600.0f)
		{
			sCoins.erase(sCoins.begin() + static_cast<long>(i));
			continue;
		}
		i++;
	}
}

static bool CollectCoin(Board* theBoard, int x, int y)
{
	if (theBoard == nullptr || sCoins.empty())
	{
		return false;
	}
	Image* aImage = CoinImage();
	const float aHalf = aImage != nullptr ? aImage->mWidth * 0.5f : 20.0f;
	for (size_t i = 0; i < sCoins.size(); i++)
	{
		const CoinDrop& aCoin = sCoins[i];
		if (x >= aCoin.mX - aHalf && x <= aCoin.mX + aHalf && y >= aCoin.mY - aHalf && y <= aCoin.mY + aHalf)
		{
			const int32_t aValue = aCoin.mValue > 0 ? aCoin.mValue : 2;
			AddYuan(theBoard, aValue);
			sCoinScore += aValue;
			theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
			sCoins.erase(sCoins.begin() + static_cast<long>(i));
			if (sCoinTime > 0 && sCoinScore >= cCoinTarget)
			{
				// 达成 3200 目标直接收工
				sCoinTime = 1;
				sCoinResult = std::format("达成目标！{} 鲸币", sCoinScore);
				sCoinResultLife = 300;
				FishLog("[coin] target reached score=%d", static_cast<int>(sCoinScore));
			}
			return true;
		}
	}
	return false;
}

// 商店按钮与面板的版面（800x600 逻辑坐标）
static constexpr int cShopBtnX = 560;
static constexpr int cShopBtnY = 76;
static constexpr int cShopBtnW = 112;
static constexpr int cShopBtnH = 40;

static constexpr int cHammerBtnX = 560;
static constexpr int cHammerBtnY = 118;
static constexpr int cHammerBtnW = 112;
static constexpr int cHammerBtnH = 40;

static constexpr int cPanelX = 250;
static constexpr int cPanelY = 100;
static constexpr int cPanelW = 300;
static constexpr int cPanelH = 190;

static constexpr int cItemCookerY = cPanelY + 52;
static constexpr int cItemRiceY = cPanelY + 96;
static constexpr int cItemH = 36;

static bool InRect(int x, int y, int rx, int ry, int rw, int rh)
{
	return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static Image* TokenImage()
{
	Image* aImage = sTokenImage;
	if (aImage == nullptr)
	{
		bool aIsNew = false;
		sTokenImage = gSexyAppBase->GetSharedImage("images\\gptfish\\gpt_token.png", "", &aIsNew);
		aImage = sTokenImage;
	}
	return aImage;
}

static void DrawFishShots(Graphics* g)
{
	if (sBullets.empty())
	{
		return;
	}
	for (const FishBullet& aBullet : sBullets)
	{
		g->SetColor(Color(255, 246, 180, 235));
		g->FillRect(static_cast<int>(aBullet.mX) - 5, static_cast<int>(aBullet.mY) - 5, 11, 11);
		g->SetColor(Color(255, 255, 255, 255));
	}
}

static void DrawTokens(Graphics* g)
{
	Image* aImage = TokenImage();
	if (aImage == nullptr || sTokens.empty())
	{
		return;
	}
	for (const TokenItem& aItem : sTokens)
	{
		float aAlpha = 1.0f;
		if (aItem.mLife < 180)
		{
			aAlpha = static_cast<float>(aItem.mLife) / 180.0f;
		}
		g->SetColorizeImages(true);
		g->SetColor(Color(255, 255, 255, static_cast<int>(255 * aAlpha)));
		const int aSize = 44;
		Rect aDest(static_cast<int>(aItem.mX) - aSize / 2, static_cast<int>(aItem.mY) - aSize / 2, aSize, aSize);
		g->DrawImage(aImage, aDest, Rect(0, 0, aImage->mWidth, aImage->mHeight));
		g->SetColorizeImages(false);
	}
}

static bool CollectToken(Board* theBoard, int x, int y)
{
	if (theBoard == nullptr || sTokens.empty())
	{
		return false;
	}
	Image* aImage = TokenImage();
	const float aHalfW = aImage != nullptr ? aImage->mWidth * 0.5f : 24.0f;
	const float aHalfH = aImage != nullptr ? aImage->mHeight * 0.5f : 24.0f;
	for (size_t i = 0; i < sTokens.size(); i++)
	{
		const TokenItem& aItem = sTokens[i];
		if (x >= aItem.mX - aHalfW && x <= aItem.mX + aHalfW && y >= aItem.mY - aHalfH && y <= aItem.mY + aHalfH)
		{
			AddYuan(theBoard, 1);
			theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
			sTokens.erase(sTokens.begin() + static_cast<long>(i));
			FishLog("[token] collected");
			return true;
		}
	}
	return false;
}

static void DrawMinigames(Board* theBoard, Graphics* g)
{
	if (!sHudOpen)
	{
		return;
	}

	// 两个迷你游戏的入口按钮
	g->SetColor(sKickAiming ? Color(120, 90, 20, 220) : Color(12, 40, 62, 200));
	g->FillRect(cKickBtnX, cKickBtnY, cKickBtnW, cKickBtnH);
	g->SetColor(Color(140, 210, 255, 220));
	g->DrawRect(cKickBtnX, cKickBtnY, cKickBtnW, cKickBtnH);
	PvzpDrawString(g, "踢球", cKickBtnX + cKickBtnW / 2, cKickBtnY + 12, Sexy::FONT_HOUSEOFTERROR16,
		Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);

	g->SetColor(sCoinTime > 0 ? Color(90, 40, 110, 220) : Color(12, 40, 62, 200));
	g->FillRect(cCoinBtnX, cCoinBtnY, cCoinBtnW, cCoinBtnH);
	g->SetColor(Color(140, 210, 255, 220));
	g->DrawRect(cCoinBtnX, cCoinBtnY, cCoinBtnW, cCoinBtnH);
	PvzpDrawString(g, "赚币", cCoinBtnX + cCoinBtnW / 2, cCoinBtnY + 12, Sexy::FONT_HOUSEOFTERROR16,
		Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);

	// 花鲸元再要一张鱼卡
	g->SetColor(Color(12, 40, 62, 200));
	g->FillRect(cFishBtnX, cFishBtnY, cFishBtnW, cFishBtnH);
	g->SetColor(Color(140, 210, 255, 220));
	g->DrawRect(cFishBtnX, cFishBtnY, cFishBtnW, cFishBtnH);
	PvzpDrawString(g, "鱼卡 50", cFishBtnX + cFishBtnW / 2, cFishBtnY + 12, Sexy::FONT_HOUSEOFTERROR16,
		Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);

	// 踢球力度条
	if (sKickAiming)
	{
		const int32_t aPower = KickPower();
		Image* aBar = sPowerBarImage;
		if (aBar == nullptr)
		{
			bool aIsNew = false;
			sPowerBarImage = gSexyAppBase->GetSharedImage("images\\claudekick\\soccer_powerbar.png", "", &aIsNew);
			aBar = sPowerBarImage;
		}
		if (aBar != nullptr)
		{
			g->DrawImage(aBar, Rect(cKickBarX - 4, cKickBarY - 8, cKickBarW + 8, cKickBarH + 16),
				Rect(0, 0, aBar->mWidth, aBar->mHeight));
		}
		g->SetColor(Color(8, 24, 36, 220));
		g->FillRect(cKickBarX, cKickBarY, cKickBarW, cKickBarH);
		g->SetColor(Color(255, 200, 60, 240));
		g->FillRect(cKickBarX + 2, cKickBarY + 2, (cKickBarW - 4) * aPower / 100, cKickBarH - 4);
		g->SetColor(Color(140, 210, 255, 220));
		g->DrawRect(cKickBarX, cKickBarY, cKickBarW, cKickBarH);
		PvzpDrawString(g, std::format("力度 {}  再点一下踢出", aPower), cKickBarX, cKickBarY - 20,
			Sexy::FONT_HOUSEOFTERROR16, Color(255, 240, 200), DrawStringJustification::DS_ALIGN_LEFT);

		Image* aDial = sDialImage;
		if (aDial == nullptr)
		{
			bool aIsNew = false;
			sDialImage = gSexyAppBase->GetSharedImage("images\\claudekick\\soccer_dial.png", "", &aIsNew);
			aDial = sDialImage;
		}
		Plant* aClaude = FindClaude(theBoard);
		if (aDial != nullptr && aClaude != nullptr)
		{
			const double aAngle = static_cast<double>(sKickPhase % 80) / 80.0 * 6.2831853;
			g->DrawImageRotatedF(aDial, aClaude->mX - aDial->mWidth * 0.5f + 40.0f,
				aClaude->mY - aDial->mHeight * 0.5f + 40.0f, aAngle);
		}
	}

	// 飞行中的球
	Image* aBall = BallImage();
	if (aBall != nullptr)
	{
		for (const KickBall& aItem : sBalls)
		{
			g->DrawImageF(aBall, aItem.mX - aBall->mWidth * 0.5f, aItem.mY - aBall->mHeight * 0.5f);
		}
	}

	// 掉落的鲸币
	Image* aCoin = CoinImage();
	if (aCoin != nullptr)
	{
		for (const CoinDrop& aItem : sCoins)
		{
			g->DrawImageF(aCoin, aItem.mX - aCoin->mWidth * 0.5f, aItem.mY - aCoin->mHeight * 0.5f);
		}
	}

	if (sCoinTime > 0)
	{
		PvzpDrawString(g, std::format("赚币 {}   剩 {} 秒", sCoinScore, sCoinTime / 60), 528, 152,
			Sexy::FONT_HOUSEOFTERROR16, Color(220, 200, 255), DrawStringJustification::DS_ALIGN_LEFT);
	}

	if (sCoinResultLife > 0)
	{
		PvzpDrawString(g, sCoinResult, 400, 300, Sexy::FONT_HOUSEOFTERROR16, Color(255, 240, 200),
			DrawStringJustification::DS_ALIGN_CENTER);
	}

	if (sKickHint > 0)
	{
		PvzpDrawString(g, "需要先在草地上种下 Claude", 400, 330, Sexy::FONT_HOUSEOFTERROR16,
			Color(255, 200, 180), DrawStringJustification::DS_ALIGN_CENTER);
	}
}

void DrawHUD(Board* theBoard, Graphics* g)
{
	if (theBoard == nullptr || g == nullptr || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		return;
	}

	// 资源：鲸元与白饭，放在种子栏右边的空位
	PvzpDrawString(g, std::format("鲸元 {}", theBoard->mFishYuan), 528, 44, Sexy::FONT_HOUSEOFTERROR16,
		Color(255, 236, 180), DrawStringJustification::DS_ALIGN_LEFT);
	PvzpDrawString(g, std::format("白饭 {}", theBoard->mFishRice), 528, 62, Sexy::FONT_HOUSEOFTERROR16,
		Color(200, 240, 255), DrawStringJustification::DS_ALIGN_LEFT);

	// 场上 Token
	DrawFishShots(g);
	DrawTokens(g);

	// 折叠菜单的入口按钮
	g->SetColor(sHudOpen ? Color(120, 90, 20, 220) : Color(12, 40, 62, 200));
	g->FillRect(cMenuBtnX, cMenuBtnY, cMenuBtnW, cMenuBtnH);
	g->SetColor(Color(140, 210, 255, 220));
	g->DrawRect(cMenuBtnX, cMenuBtnY, cMenuBtnW, cMenuBtnH);
	PvzpDrawString(g, "菜单", cMenuBtnX + cMenuBtnW / 2, cMenuBtnY + 12, Sexy::FONT_HOUSEOFTERROR16,
		Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);

	if (sHudOpen)
	{
		g->SetColor(Color(10, 26, 40, 228));
		g->FillRect(cMenuPanelX, cMenuPanelY, cMenuPanelW, cMenuPanelH);
		g->SetColor(Color(140, 210, 255, 220));
		g->DrawRect(cMenuPanelX, cMenuPanelY, cMenuPanelW, cMenuPanelH);

		// 商店按钮
		g->SetColor(Color(12, 40, 62, 200));
		g->FillRect(cShopBtnX, cShopBtnY, cShopBtnW, cShopBtnH);
		g->SetColor(Color(140, 210, 255, 220));
		g->DrawRect(cShopBtnX, cShopBtnY, cShopBtnW, cShopBtnH);
		PvzpDrawString(g, "商店", cShopBtnX + cShopBtnW / 2, cShopBtnY + 12, Sexy::FONT_HOUSEOFTERROR16,
			Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);

		// 锤子按钮（点一下再点僵尸：花鲸元砸死僵尸）
		g->SetColor(sHammerArmed ? Color(120, 30, 30, 220) : Color(12, 40, 62, 200));
		g->FillRect(cHammerBtnX, cHammerBtnY, cHammerBtnW, cHammerBtnH);
		g->SetColor(sHammerArmed ? Color(255, 170, 140, 240) : Color(140, 210, 255, 220));
		g->DrawRect(cHammerBtnX, cHammerBtnY, cHammerBtnW, cHammerBtnH);
		PvzpDrawString(g, std::format("锤子 {}", cHammerCost), cHammerBtnX + cHammerBtnW / 2, cHammerBtnY + 12,
			Sexy::FONT_HOUSEOFTERROR16, Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);
	}

	// Q弹曲名（唱歌中）或「全场 Q弹」剩余时间（吃过白饭）
	QtanScan();
	if (sQtanFull > 0)
	{
		PvzpDrawString(g, std::format("全场Q弹 {}s", sQtanFull / 60), 528, 182, Sexy::FONT_HOUSEOFTERROR16,
			Color(255, 220, 150), DrawStringJustification::DS_ALIGN_LEFT);
	}
	else if (sQtanSinger != nullptr)
	{
		PvzpDrawString(g, std::format("♪ {}", QtanTrackName()), 528, 182, Sexy::FONT_HOUSEOFTERROR16,
			Color(180, 255, 200), DrawStringJustification::DS_ALIGN_LEFT);
	}

	DrawMinigames(theBoard, g);

	if (!sShopOpen)
	{
		return;
	}

	g->SetColor(Color(10, 26, 40, 228));
	g->FillRect(cPanelX, cPanelY, cPanelW, cPanelH);
	g->SetColor(Color(140, 210, 255, 220));
	g->DrawRect(cPanelX, cPanelY, cPanelW, cPanelH);

	PvzpDrawString(g, "大白饭商店", cPanelX + cPanelW / 2, cPanelY + 10, Sexy::FONT_HOUSEOFTERROR16,
		Color(255, 246, 214), DrawStringJustification::DS_ALIGN_CENTER);

	g->SetColor(theBoard->mFishYuan >= 1500 ? Color(20, 70, 46, 220) : Color(60, 30, 30, 200));
	g->FillRect(cPanelX + 12, cItemCookerY, cPanelW - 24, cItemH);
	PvzpDrawString(g, "电饭煲   1500 鲸元", cPanelX + 22, cItemCookerY + 10, Sexy::FONT_HOUSEOFTERROR16,
		Color(230, 255, 230), DrawStringJustification::DS_ALIGN_LEFT);

	g->SetColor(theBoard->mFishYuan >= 300 ? Color(20, 70, 46, 220) : Color(60, 30, 30, 200));
	g->FillRect(cPanelX + 12, cItemRiceY, cPanelW - 24, cItemH);
	PvzpDrawString(g, "大白饭 +1   300 鲸元", cPanelX + 22, cItemRiceY + 10, Sexy::FONT_HOUSEOFTERROR16,
		Color(230, 255, 230), DrawStringJustification::DS_ALIGN_LEFT);

	PvzpDrawString(g, "右键关闭商店", cPanelX + cPanelW / 2, cPanelY + cPanelH - 28, Sexy::FONT_HOUSEOFTERROR16,
		Color(180, 200, 220), DrawStringJustification::DS_ALIGN_CENTER);
}

static bool BuyCooker(Board* theBoard)
{
	if (!SpendYuan(theBoard, 1500))
	{
		return false;
	}
	for (int aGridX = 0; aGridX < MAX_GRID_SIZE_X; aGridX++)
	{
		for (int aGridY = 0; aGridY < MAX_GRID_SIZE_Y; aGridY++)
		{
			if (theBoard->CanPlantAt(aGridX, aGridY, SeedType::SEED_RICECOOKER) == PlantingReason::PLANTING_OK)
			{
				theBoard->AddPlant(aGridX, aGridY, SeedType::SEED_RICECOOKER, SeedType::SEED_NONE);
				FishLog("[shop] cooker at %d,%d", aGridX, aGridY);
				return true;
			}
		}
	}
	theBoard->mFishYuan += 1500;  // 没地方放就退钱
	return false;
}

// 锤鱼：按原版文案给每种鱼触发特殊效果
static bool SmashPlant(Board* theBoard, int x, int y)
{
	if (theBoard == nullptr)
	{
		return false;
	}
	for (Plant* aPlant : theBoard->mPlants)
	{
		if (aPlant == nullptr || !IsModSeed(aPlant->mSeedType) || aPlant->mPlantHealth <= 0)
		{
			continue;
		}
		if (!InRect(x, y, aPlant->mX - 10, aPlant->mY - 20, 104, 130))
		{
			continue;
		}

		switch (aPlant->mSeedType)
		{
		case SeedType::SEED_GUNFISH:
			// 敲睡着的打枪鱼能缩短睡眠
			if (aPlant->mFishState == 3)
			{
				aPlant->mFishTimer = 0;
				SetState(aPlant, 0);
				FishLog("[hammer] wake gunfish");
			}
			break;
		case SeedType::SEED_GPTFISH:
			// 敲正常 GPT 能让她流口水
			aPlant->mFishAux = 3;
			SetState(aPlant, 3);
			FishLog("[hammer] gpt drool");
			break;
		case SeedType::SEED_EATRICEFISH:
			// 敲干饭鱼能取出储存的 Token
			{
				const int32_t aSpit = std::min<int32_t>(aPlant->mFishToken, 100);
				aPlant->mFishToken -= aSpit;
				for (int i = 0; i < aSpit / 10; i++)
				{
					SpawnTokenAt(aPlant->mX + 16.0f + static_cast<float>(i) * 14.0f, aPlant->mY + 46.0f, 2);
				}
				FishLog("[hammer] eatrice spit %d left=%d", aSpit, aPlant->mFishToken);
			}
			break;
		default:
			break;
		}

		theBoard->mApp->PlayFoley(FoleyType::FOLEY_GRAVEBUSTERCHOMP);
		return true;
	}
	return false;
}

static bool SmashZombie(Board* theBoard, int x, int y)
{
	for (Zombie* aZombie : theBoard->mZombies)
	{
		if (aZombie == nullptr || aZombie->mDead)
		{
			continue;
		}
		Rect aRect = aZombie->GetZombieRect();
		if (x >= aRect.mX - 15 && x <= aRect.mX + aRect.mWidth + 15 &&
			y >= aRect.mY - 60 && y <= aRect.mY + aRect.mHeight + 60)
		{
			aZombie->TakeDamage(1800, 0);
			theBoard->mApp->PlayFoley(FoleyType::FOLEY_GRAVEBUSTERCHOMP);
			FishLog("[hammer] smash at %d,%d", x, y);
			return true;
		}
	}
	return false;
}

bool MouseDown(Board* theBoard, int x, int y, int theClickCount)
{
	if (theBoard == nullptr)
	{
		return false;
	}

	if (theClickCount < 0)
	{
		// 右键：先关商店再收菜单，然后解除锤子，否则给 Q弹鱼切歌
		if (sShopOpen)
		{
			sShopOpen = false;
			return true;
		}
		if (sHudOpen)
		{
			sHudOpen = false;
			return true;
		}
		if (sHammerArmed)
		{
			sHammerArmed = false;
			return true;
		}
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_QTANFISH &&
				InRect(x, y, aPlant->mX - 20, aPlant->mY - 20, 120, 130))
			{
				return QtanNext(aPlant);
			}
		}
		return false;
	}

	// 折叠菜单开关
	if (InRect(x, y, cMenuBtnX, cMenuBtnY, cMenuBtnW, cMenuBtnH))
	{
		sHudOpen = !sHudOpen;
		if (!sHudOpen)
		{
			sShopOpen = false;
			sHammerArmed = false;
		}
		theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
		return true;
	}

	if (sHudOpen)
	{
		if (InRect(x, y, cShopBtnX, cShopBtnY, cShopBtnW, cShopBtnH))
		{
			sShopOpen = !sShopOpen;
			theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
			return true;
		}

		if (InRect(x, y, cHammerBtnX, cHammerBtnY, cHammerBtnW, cHammerBtnH))
		{
			if (sHammerArmed)
			{
				sHammerArmed = false;
			}
			else if (theBoard->mFishYuan >= cHammerCost)
			{
				sHammerArmed = true;
				theBoard->mApp->PlayFoley(FoleyType::FOLEY_BLEEP);
			}
			return true;
		}

		if (InRect(x, y, cKickBtnX, cKickBtnY, cKickBtnW, cKickBtnH))
		{
			StartKick(theBoard);
			return true;
		}
		if (InRect(x, y, cCoinBtnX, cCoinBtnY, cCoinBtnW, cCoinBtnH))
		{
			StartCoinGame(theBoard);
			return true;
		}
		if (InRect(x, y, cFishBtnX, cFishBtnY, cFishBtnW, cFishBtnH))
		{
			if (GiveFishCard(theBoard))
			{
				theBoard->mApp->PlayFoley(FoleyType::FOLEY_CHIME);
			}
			return true;
		}
		if (InRect(x, y, cMenuPanelX, cMenuPanelY, cMenuPanelW, cMenuPanelH))
		{
			return true;
		}

		// 点面板外面就收起来，顺便吃掉这一下点击，避免误种
		sHudOpen = false;
		sShopOpen = false;
		return true;
	}

	// 锤子已举起：点鱼触发特殊效果，点僵尸直接砸
	if (sHammerArmed)
	{
		if (theBoard->mFishYuan < cHammerCost || sHammerCooldown > 0)
		{
			sHammerArmed = false;
			return true;
		}
		if (SmashPlant(theBoard, x, y) || SmashZombie(theBoard, x, y))
		{
			SpendYuan(theBoard, cHammerCost);
			sHammerArmed = false;
			sHammerCooldown = cHammerCooldown;
		}
		return true;
	}

	// 迷你游戏：踢球瞄准中再点一下即踢出
	if (sKickAiming)
	{
		FireKick(theBoard);
		return true;
	}
	if (CollectCoin(theBoard, x, y))
	{
		return true;
	}

	// 点 Token 收进鲸元
	if (CollectToken(theBoard, x, y))
	{
		return true;
	}

	if (sShopOpen)
	{
		if (InRect(x, y, cPanelX + 12, cItemCookerY, cPanelW - 24, cItemH))
		{
			if (BuyCooker(theBoard))
			{
				theBoard->mApp->PlayFoley(FoleyType::FOLEY_CHIME);
			}
			return true;
		}
		if (InRect(x, y, cPanelX + 12, cItemRiceY, cPanelW - 24, cItemH))
		{
			if (SpendYuan(theBoard, 300))
			{
				if (theBoard->mFishRice < 5)
				{
					AddRice(theBoard, 1);
				}
				theBoard->mApp->PlayFoley(FoleyType::FOLEY_CHIME);
			}
			return true;
		}
		if (InRect(x, y, cPanelX, cPanelY, cPanelW, cPanelH))
		{
			return true;
		}
		sShopOpen = false;
	}

	// 左键点 Q弹鱼：开/关唱歌
	for (Plant* aPlant : theBoard->mPlants)
	{
		if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_QTANFISH &&
			InRect(x, y, aPlant->mX - 20, aPlant->mY - 20, 120, 130))
		{
			return QtanToggle(aPlant);
		}
	}

	return false;
}

void TickBoard(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}

	// 迷你游戏：踢球与赚币
	if (sKickAiming)
	{
		sKickPhase += 2;
	}
	if (sKickHint > 0)
	{
		--sKickHint;
	}
	UpdateBalls(theBoard);
	UpdateCoins(theBoard);
	UpdateBullets(theBoard);

	if (sHammerCooldown > 0)
	{
		--sHammerCooldown;
	}
	if (sQtanFull > 0)
	{
		--sQtanFull;
	}
	// 唱歌的那只鱼死了就自动停
	if (sQtanSinger != nullptr && sQtanSinger->mPlantHealth <= 0)
	{
		sQtanSinger = nullptr;
	}

	// 每 600 帧打一条全局状态，方便无显示器冒烟时判断关卡是否真的在推进
	static int32_t sStatTick = 0;
	sStatTick++;
	if (sStatTick % 600 == 0)
	{
		FishLog("[stat] main=%d zombies=%d plants=%d sun=%d yuan=%d rice=%d tokens=%d bullets=%d",
			theBoard->mMainCounter, static_cast<int>(theBoard->mZombies.mSize),
			static_cast<int>(theBoard->mPlants.mSize), theBoard->mSunMoney, theBoard->mFishYuan,
			theBoard->mFishRice, static_cast<int>(sTokens.size()), static_cast<int>(sBullets.size()));
	}

	// Token 寿命
	for (size_t i = 0; i < sTokens.size();)
	{
		if (--sTokens[i].mLife <= 0)
		{
			sTokens.erase(sTokens.begin() + static_cast<long>(i));
			continue;
		}
		i++;
	}

	// Q弹激励：被激励的植物每秒回 20 血
	static int32_t sHealTick = 0;
	sHealTick++;
	if (sHealTick % 60 == 0)
	{
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && IsFishPlant(aPlant->mSeedType) && aPlant->mPlantHealth > 0 &&
				aPlant->mPlantHealth < aPlant->mPlantMaxHealth && IsQtanBuffed(aPlant))
			{
				aPlant->mPlantHealth = std::min(aPlant->mPlantMaxHealth, aPlant->mPlantHealth + 20);
			}
		}
	}
}

void ResetTokens()
{
	sTokens.clear();
	sBullets.clear();
	sBalls.clear();
	sCoins.clear();
	sQtanSinger = nullptr;
	sQtanFull = 0;
	sHammerCooldown = 0;
	sKickAiming = false;
	sKickPhase = 0;
	sKickHits = 0;
	sKickHint = 0;
	sCoinTime = 0;
	sCoinScore = 0;
	sCoinResult.clear();
	sCoinResultLife = 0;
	sStockedBoard = nullptr;
	sFishCardCycle = 0;
	sHudOpen = false;
	sShopOpen = false;
	sHammerArmed = false;
}

void LoadProfile(Board* theBoard)
{
	if (theBoard == nullptr)
	{
		return;
	}
	// 存档只记历史总收入；每局按一半折算成可花的鲸元，上限 2000
	const int32_t aTotal = LoadProfileYuanTotal();
	const int32_t aGrant = std::min<int32_t>(2000, aTotal / 2);
	theBoard->mFishYuan = aGrant;
	theBoard->mFishYuanTotal = aTotal;
	FishLog("[profile] total=%d grant=%d", aTotal, aGrant);
}

// ------------------------------------------------------------------ 冒烟自测
// 设 PVZ_FISH_AUTOTEST=1 启动，等标题加载完就直接开 1-1 并每隔 60 帧种下一种鱼，
// 用来在没有显示器 / 桌面锁屏的情况下验证贴图、绘制、伤害链路不会崩。
void AutoTest(LawnApp* theApp, Board* theBoard)
{
	static int32_t sAutoFrame = 0;
	static int32_t sAutoTick = 0;
	static int32_t sAutoIndex = 0;
	static bool sAutoStarted = false;

	if (theApp == nullptr || std::getenv("PVZ_FISH_AUTOTEST") == nullptr)
	{
		return;
	}

	if (!sAutoStarted)
	{
		sAutoFrame++;
		if (sAutoFrame % 120 == 0)
		{
			FishLog("[autotest] wait frame=%d scene=%d board=%p", sAutoFrame,
				static_cast<int>(theApp->mGameScene), static_cast<void*>(theBoard));
		}
		// 不等标题画面被点击：加载完（约 300 帧）且还没有 Board 就直接开新局
		if (sAutoFrame < 300 || theApp->mBoard != nullptr)
		{
			return;
		}
		FishLog("[autotest] new game at frame=%d scene=%d", sAutoFrame, static_cast<int>(theApp->mGameScene));
		theApp->NewGame();
		theApp->StartPlaying();
		sAutoStarted = true;
		// 跳过过场与教学：教学状态不清掉的话 UpdateZombieSpawning 会一直提前 return，僵尸永远不来
		if (theApp->mBoard != nullptr && theApp->mBoard->mCutScene != nullptr)
		{
			theApp->mBoard->mCutScene->mSeedChoosing = false;
			theApp->mBoard->mCutScene->CancelIntro();
		}
		if (theApp->mBoard != nullptr)
		{
			theApp->mBoard->mTutorialState = TutorialState::TUTORIAL_OFF;
		}
		FishLog("[autotest] scene=%d tutorial=%d", static_cast<int>(theApp->mGameScene),
			theApp->mBoard != nullptr ? static_cast<int>(theApp->mBoard->mTutorialState) : -1);
		return;
	}

	if (theBoard == nullptr)
	{
		return;
	}

	sAutoTick++;

	if (sAutoIndex < 10)
	{
		if (sAutoTick % 60 != 0)
		{
			return;
		}

		static constexpr SeedType kAutoTypes[10] = {
			SeedType::SEED_BLUEFISH, SeedType::SEED_GUNFISH, SeedType::SEED_TOKENFISH,
			SeedType::SEED_QTANFISH, SeedType::SEED_GPTFISH, SeedType::SEED_EATRICEFISH,
			SeedType::SEED_USERSUNFLOWER, SeedType::SEED_CLAUDE, SeedType::SEED_RICECOOKER,
			SeedType::SEED_BLUEFISH };
		// 1-1 原版只有第 2 行是草地（其余泥土），自动测试先把整块地铺成草地，才能一次种满 10 种
		if (sAutoIndex == 0)
		{
			for (int32_t aX = 0; aX < MAX_GRID_SIZE_X; aX++)
			{
				for (int32_t aY = 0; aY < MAX_GRID_SIZE_Y; aY++)
				{
					theBoard->mGridSquareType[aX][aY] = GridSquareType::GRIDSQUARE_GRASS;
				}
			}
			FishLog("[autotest] all squares forced to grass");
		}
		const int32_t aGridX = 1 + (sAutoIndex % 5);
		const int32_t aGridY = 2 + (sAutoIndex / 5);
		const SeedType aType = kAutoTypes[sAutoIndex];
		const PlantingReason aReason = theBoard->CanPlantAt(aGridX, aGridY, aType);
		if (aReason == PlantingReason::PLANTING_OK)
		{
			Plant* aPlant = theBoard->AddPlant(aGridX, aGridY, aType, SeedType::SEED_NONE);
			FishLog("[autotest] planted %d at %d,%d -> %p", static_cast<int>(aType), static_cast<int>(aGridX),
				static_cast<int>(aGridY), static_cast<void*>(aPlant));
		}
		else
		{
			FishLog("[autotest] skip %d at %d,%d reason=%d", static_cast<int>(aType), static_cast<int>(aGridX),
				static_cast<int>(aGridY), static_cast<int>(aReason));
		}
		sAutoIndex++;
		return;
	}

	// 种完十种鱼之后，按阶段把其余链路都跑一遍
	static int32_t sAutoPhase = 0;
	if (sAutoTick % 150 != 0)
	{
		return;
	}

	sAutoPhase++;
	switch (sAutoPhase)
	{
	case 1:
		for (int aY = 0; aY < MAX_GRID_SIZE_Y; aY++)
		{
			for (int aX = 0; aX < MAX_GRID_SIZE_X; aX++)
			{
				FishLog("[grid] %d,%d type=%d", aX, aY, static_cast<int>(theBoard->mGridSquareType[aX][aY]));
			}
		}
		AddYuan(theBoard, 3000);
		FishLog("[autotest] add yuan, now=%d", theBoard->mFishYuan);
		break;

	case 2:
		FishLog("[autotest] buy cooker -> %d", BuyCooker(theBoard) ? 1 : 0);
		break;

	case 3:
		AddRice(theBoard, 2);
		FishLog("[autotest] rice=%d", theBoard->mFishRice);
		break;

	case 4:
	{
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && IsFishPlant(aPlant->mSeedType))
			{
				OnRicePlanted(aPlant);
				FishLog("[autotest] rice fed to seed=%d buff=%d hp=%d", static_cast<int>(aPlant->mSeedType),
					aPlant->mFishBuff, aPlant->mPlantHealth);
				break;
			}
		}
		break;
	}

	case 5:
	{
		Plant* aQtan = nullptr;
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_QTANFISH)
			{
				aQtan = aPlant;
				break;
			}
		}
		FishLog("[autotest] qtan toggle=%d singer=%d", QtanToggle(aQtan) ? 1 : 0, aQtan != nullptr ? 1 : 0);
		break;
	}

	case 6:
	{
		Plant* aQtan = nullptr;
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_QTANFISH)
			{
				aQtan = aPlant;
				break;
			}
		}
		FishLog("[autotest] qtan next=%d", QtanNext(aQtan) ? 1 : 0);
		break;
	}

	case 7:
	{
		Zombie* aZombie = nullptr;
		for (Zombie* z : theBoard->mZombies)
		{
			if (z != nullptr && !z->mDead)
			{
				aZombie = z;
				break;
			}
		}
		if (aZombie != nullptr)
		{
			Rect aRect = aZombie->GetZombieRect();
			FishLog("[autotest] hammer=%d", SmashZombie(theBoard, aRect.mX + aRect.mWidth / 2,
				aRect.mY + aRect.mHeight / 2) ? 1 : 0);
		}
		else
		{
			FishLog("[autotest] hammer skipped (no zombie yet)");
		}
		break;
	}

	case 8:
		StartKick(theBoard);
		FireKick(theBoard);
		FishLog("[autotest] kick balls=%d", static_cast<int>(sBalls.size()));
		break;

	case 9:
		StartCoinGame(theBoard);
		FishLog("[autotest] coin game started");
		break;

	case 10:
	{
		// 锤鱼：打枪鱼缩短睡眠、GPT 流口水、干饭鱼吐 Token
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant == nullptr)
			{
				continue;
			}
			if (aPlant->mSeedType == SeedType::SEED_GUNFISH || aPlant->mSeedType == SeedType::SEED_GPTFISH ||
				aPlant->mSeedType == SeedType::SEED_EATRICEFISH)
			{
				const bool aHit = SmashPlant(theBoard, aPlant->mX + 40, aPlant->mY + 50);
				FishLog("[autotest] hammer seed=%d hit=%d", static_cast<int>(aPlant->mSeedType), aHit ? 1 : 0);
			}
		}
		break;
	}

	case 11:
	{
		// 白饭喂给蓝色大肥鱼：下一击三个盆
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_BLUEFISH)
			{
				OnRicePlanted(aPlant);
				FishLog("[autotest] bluefish rice buff=%d", aPlant->mFishBuff);
				break;
			}
		}
		break;
	}

	case 12:
	{
		// 白饭喂给 Q弹鱼：全屏 Q弹 15 秒
		for (Plant* aPlant : theBoard->mPlants)
		{
			if (aPlant != nullptr && aPlant->mSeedType == SeedType::SEED_QTANFISH)
			{
				OnRicePlanted(aPlant);
				FishLog("[autotest] qtan full=%d singer=%d", sQtanFull, sQtanSinger != nullptr ? 1 : 0);
				break;
			}
		}
		break;
	}

	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// 封面：换成大肥鱼版插画 + 「大肥鱼版」logo + 游动的蓝色大肥鱼
// ---------------------------------------------------------------------------

static SharedImageRef sTitleBg;
static SharedImageRef sTitleLogo;
static SharedImageRef sTitleSign;
static int32_t sTitleTick = 0;
static bool sTitleTried = false;

static void LoadTitleArt()
{
	if (sTitleTried)
	{
		return;
	}
	sTitleTried = true;
	bool aIsNew = false;
	sTitleBg = gSexyAppBase->GetSharedImage("images\\pvzp\\title_background.png", "", &aIsNew);
	sTitleLogo = gSexyAppBase->GetSharedImage("images\\pvzp\\title_addon.png", "", &aIsNew);
	sTitleSign = gSexyAppBase->GetSharedImage("images\\pvzp\\author_sign.png", "", &aIsNew);
	Image* aBgImg = sTitleBg;
	Image* aLogoImg = sTitleLogo;
	Image* aSignImg = sTitleSign;
	FishLog("[title] bg=%d logo=%d sign=%d", aBgImg != nullptr ? 1 : 0, aLogoImg != nullptr ? 1 : 0,
		aSignImg != nullptr ? 1 : 0);
}

void DrawTitleBackground(Sexy::Graphics* theGraphics, int theWidth, int theHeight)
{
	LoadTitleArt();
	Image* aBg = sTitleBg;
	if (aBg != nullptr)
	{
		theGraphics->DrawImage(aBg, 0, 0, theWidth, theHeight);
		return;
	}
	theGraphics->SetColor(Color(10, 34, 58));
	theGraphics->FillRect(0, 0, theWidth, theHeight);
}

void DrawTitleForeground(Sexy::Graphics* theGraphics, int theWidth, int theHeight)
{
	sTitleTick++;
	LoadTitleArt();

	// 「大肥鱼版」logo：贴在原版 PvZ 标下方，轻微上下浮动
	Image* aLogo = sTitleLogo;
	if (aLogo != nullptr)
	{
		const int aW = 360;
		const int aH = aLogo->mHeight * aW / aLogo->mWidth;
		const float aBob = static_cast<float>(std::sin(sTitleTick * 0.05) * 4.0);
		theGraphics->SetColorizeImages(true);
		theGraphics->SetColor(Color(255, 255, 255, 245));
		theGraphics->DrawImage(aLogo, (theWidth - aW) / 2, static_cast<int>(124 + aBob), aW, aH);
		theGraphics->SetColorizeImages(false);
	}

	// 游动的蓝色大肥鱼：在天空区域来回游，三只错开位置与大小
	for (int32_t i = 0; i < 3; i++)
	{
		const int32_t aFrame = (sTitleTick / 6 + i * 16) % 49;
		Image* aFish = LoadFrame(SeedType::SEED_BLUEFISH, 0, aFrame);
		if (aFish == nullptr)
		{
			continue;
		}
		const int aW = 86 + i * 20;
		const int aH = aFish->mHeight * aW / aFish->mWidth;
		const float aSpan = static_cast<float>(theWidth + aW * 2);
		const float aSpeed = 1.1f + 0.5f * static_cast<float>(i);
		float aX = std::fmod(sTitleTick * aSpeed + i * 280.0f, aSpan) - aW;
		const float aY = static_cast<float>(286 + i * 34);
		theGraphics->SetColorizeImages(true);
		theGraphics->SetColor(Color(255, 255, 255, 205));
		theGraphics->DrawImage(aFish, static_cast<int>(aX), static_cast<int>(aY), aW, aH);
		theGraphics->SetColorizeImages(false);
	}

	// 署名
	Image* aSign = sTitleSign;
	if (aSign != nullptr)
	{
		const int aSW = 140;
		const int aSH = aSign->mHeight * aSW / aSign->mWidth;
		theGraphics->SetColorizeImages(true);
		theGraphics->SetColor(Color(255, 255, 255, 190));
		theGraphics->DrawImage(aSign, theWidth - aSW - 10, theHeight - aSH - 8, aSW, aSH);
		theGraphics->SetColorizeImages(false);
	}
}

bool BlockZombieBite(Plant* thePlant)
{
	if (thePlant == nullptr || thePlant->mSeedType != SeedType::SEED_TOKENFISH)
	{
		return false;
	}
	return thePlant->mFishBuff > 0;
}

// 主菜单桌宠：三只漂浮的蓝色大肥鱼，按住就能拖到任意位置（像桌面宠物那样）
struct PetFish
{
	float   mX;
	float   mY;
	float   mVX;
	int32_t mBaseFrame;
	bool    mDragged;
};

static PetFish sPetFish[3];
static bool sPetInit = false;
static int32_t sPetTick = 0;
static int32_t sPetDragIndex = -1;
static int32_t sPetDragOffX = 0;
static int32_t sPetDragOffY = 0;
static const int32_t kPetFishWidth[3] = { 88, 70, 104 };

static void PetFishMeasure(int theIndex, int* theWidth, int* theHeight)
{
	int32_t aW = kPetFishWidth[theIndex];
	int32_t aH = aW;
	Image* aFish = LoadFrame(SeedType::SEED_BLUEFISH, 0, 0);
	if (aFish != nullptr && aFish->mWidth > 0)
	{
		aH = aW * aFish->mHeight / aFish->mWidth;
	}
	*theWidth = aW;
	*theHeight = aH;
}

static float PetFishBob(int theIndex)
{
	return std::sin((sPetTick + theIndex * 47) * 0.025f) * 10.0f;
}

static void PetFishInit(int theWidth, [[maybe_unused]] int theHeight)
{
	for (int32_t i = 0; i < 3; i++)
	{
		// 放在右上天空区域，别压住菜单按钮
		sPetFish[i].mX = static_cast<float>(theWidth - 310 + i * 74);
		sPetFish[i].mY = static_cast<float>(108 + i * 58);
		sPetFish[i].mVX = (i % 2 == 0) ? 0.45f : -0.38f;
		sPetFish[i].mBaseFrame = i * 13;
		sPetFish[i].mDragged = false;
	}
	sPetInit = true;
}

void MenuFishReset()
{
	sPetInit = false;
	sPetDragIndex = -1;
}

bool MenuFishMouseDown(int x, int y)
{
	if (!sPetInit)
	{
		return false;
	}
	for (int32_t i = 2; i >= 0; i--)
	{
		PetFish& aFish = sPetFish[i];
		int aW = 0;
		int aH = 0;
		PetFishMeasure(i, &aW, &aH);
		const float aLeft = aFish.mX;
		const float aTop = aFish.mY + PetFishBob(i);
		if (x >= aLeft - 8.0f && x <= aLeft + aW + 8.0f && y >= aTop - 8.0f && y <= aTop + aH + 8.0f)
		{
			aFish.mDragged = true;
			sPetDragIndex = i;
			sPetDragOffX = x - static_cast<int32_t>(aLeft);
			sPetDragOffY = y - static_cast<int32_t>(aTop);
			return true;
		}
	}
	return false;
}

void MenuFishMouseDrag(int x, int y)
{
	if (!sPetInit || sPetDragIndex < 0 || sPetDragIndex > 2)
	{
		return;
	}
	PetFish& aFish = sPetFish[sPetDragIndex];
	aFish.mX = static_cast<float>(x - sPetDragOffX);
	aFish.mY = static_cast<float>(y - sPetDragOffY) - PetFishBob(sPetDragIndex);
}

void MenuFishMouseUp()
{
	if (!sPetInit || sPetDragIndex < 0 || sPetDragIndex > 2)
	{
		sPetDragIndex = -1;
		return;
	}
	sPetFish[sPetDragIndex].mDragged = false;
	sPetDragIndex = -1;
}

// 主菜单装饰：在墓地背景上叠几只云里游的蓝色大肥鱼（可拖拽）
void DrawMenuDecoration(Sexy::Graphics* theGraphics, int theWidth, int theHeight)
{
	if (theGraphics == nullptr)
	{
		return;
	}
	if (!sPetInit)
	{
		PetFishInit(theWidth, theHeight);
	}
	sPetTick++;
	for (int32_t i = 0; i < 3; i++)
	{
		PetFish& aFish = sPetFish[i];
		int aW = 0;
		int aH = 0;
		PetFishMeasure(i, &aW, &aH);
		if (!aFish.mDragged)
		{
			aFish.mX += aFish.mVX;
			if (aFish.mX > static_cast<float>(theWidth))
			{
				aFish.mX = -static_cast<float>(aW);
			}
			else if (aFish.mX < -static_cast<float>(aW))
			{
				aFish.mX = static_cast<float>(theWidth);
			}
		}
		const int32_t aFrame = (sPetTick / 6 + aFish.mBaseFrame) % 49;
		Image* aImage = LoadFrame(SeedType::SEED_BLUEFISH, 0, aFrame);
		if (aImage == nullptr)
		{
			continue;
		}
		theGraphics->SetColorizeImages(true);
		theGraphics->SetColor(aFish.mDragged ? Color(255, 255, 255, 235) : Color(255, 255, 255, 185));
		theGraphics->DrawImage(aImage, static_cast<int>(aFish.mX), static_cast<int>(aFish.mY + PetFishBob(i)), aW, aH);
		theGraphics->SetColorizeImages(false);
	}
}

// 选关动画：从土里伸出的大肥鱼手（原版这里伸的是僵尸手）
static bool sHandActive = false;
static int32_t sHandTick = 0;
static SharedImageRef sHandImage;

void StartFishHand()
{
	sHandActive = true;
	sHandTick = 0;
}

void UpdateFishHand()
{
	if (sHandActive)
	{
		sHandTick++;
	}
}

void DrawFishHand(Sexy::Graphics* theGraphics)
{
	if (theGraphics == nullptr || !sHandActive)
	{
		return;
	}
	Image* aHand = sHandImage;
	if (aHand == nullptr)
	{
		sHandImage = gSexyAppBase->GetSharedImage("images/pvzp/fish_hand.png", "", nullptr);
		aHand = sHandImage;
		if (aHand == nullptr)
		{
			sHandActive = false;
			return;
		}
	}
	const float aT = std::min(1.0f, static_cast<float>(sHandTick) / 42.0f);
	const float aEase = 1.0f - (1.0f - aT) * (1.0f - aT);
	const int32_t aW = 236;
	const int32_t aH = aHand->mHeight * aW / aHand->mWidth;
	const int32_t aY = static_cast<int32_t>((1.0f - aEase) * 320.0f) - 60;
	const int32_t aX = -34 + static_cast<int32_t>(std::sin(sHandTick * 0.07f) * 5.0f);
	theGraphics->DrawImage(aHand, aX, aY, aW, aH);
}

}  // namespace FishMod
