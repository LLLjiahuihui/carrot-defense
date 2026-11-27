/*
 * ============================================================================
 *  保卫萝卜 · Carrot Defense   —— C 语言版 (raylib)
 * ----------------------------------------------------------------------------
 *  由 carrot-defense.html (JavaScript + Canvas) 忠实移植而来。
 *  玩法、数值、关卡、波次、炮塔/怪物/装扮种类与原版完全一致。
 *  仅将渲染层由 Canvas 2D 改为 raylib，音效由 WebAudio 改为程序化 PCM。
 *
 *  单文件工程：src/carrot-defense.c
 *  编译方法见仓库根目录 README.md
 * ============================================================================
 */
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* ========================= 基础常量 ========================= */
#define W 1080.0f
#define H 720.0f
#define TOPBAR_H 48
#define WIN_H (720 + TOPBAR_H)
#define MAXLV 4
#define WAVES_PER_LEVEL 20
#define TOTAL_LEVELS 15
#define NSLOTS 34
#define MAXE 1200
#define MAXB 2000
#define MAXF 2400
#define MAXT 700
#define MAXS 600
#define MAXOBS 20
#define MAXBTN 96

#define PI 3.14159265358979323846f
#define R2D (180.0f/PI)
#define MKC(h) ((Color){(unsigned char)(((h)>>16)&255),(unsigned char)(((h)>>8)&255),(unsigned char)((h)&255),255})
static float gAlpha = 1.0f;
static float clampf(float v,float a,float b){ return v<a?a:(v>b?b:v); }
static Color A(unsigned int hex,float a){ Color c=MKC(hex); c.a=(unsigned char)(clampf(a,0,1)*gAlpha*255); return c; }
static Color ALPHA(Color c,float a){ Color r=c; r.a=(unsigned char)(clampf(a,0,1)*gAlpha*255); return r; }
static float frnd(void){ return (float)rand()/(float)RAND_MAX; }
static float dist2(float ax,float ay,float bx,float by){ float dx=ax-bx,dy=ay-by; return dx*dx+dy*dy; }

typedef Vector2 Vec2;  /* 直接复用 raylib 的 Vector2，避免类型不匹配 */

/* 圆角矩形描边：手绘以规避 raylib 各版本 API 差异 */
static void rrLines(Rectangle r,float round,int seg,Color c){
  float rad=round*fminf(r.width,r.height)/2;
  if(rad<0.5f){ DrawRectangleLinesEx(r,1,c); return; }
  int n=seg>0?seg:8;
  Vec2 prev={0,0};int first=1;
  float corners[4][2]={{r.x+r.width-rad,r.y+rad},{r.x+r.width-rad,r.y+r.height-rad},
                       {r.x+rad,r.y+r.height-rad},{r.x+rad,r.y+rad}};
  float starts[4]={-PI/2,0,PI/2,PI};
  for(int k=0;k<4;k++){
    for(int i=0;i<=n;i++){
      float a=starts[k]+(PI/2)*i/n;
      Vec2 p={corners[k][0]+cosf(a)*rad,corners[k][1]+sinf(a)*rad};
      if(!first) DrawLineEx(prev,p,1,c);
      prev=p;first=0;
    }
  }
}

/* ========================= 数据表 ========================= */
/* 蛇形长路（无自交），行进总长约 3190 */
static const Vec2 PATH[] = {
  {-40,165},{320,165},{320,360},{620,360},{620,185},
  {900,185},{900,450},{220,450},{220,590},{960,590},{960,645}
};
#define NPATH ((int)(sizeof(PATH)/sizeof(PATH[0])))
static const Vec2 CARROT = {960,657};

static const Vec2 SLOTS[NSLOTS] = {
  {98,231},{98,99},{190,231},{190,99},{282,99},
  {386,211},{254,303},{386,303},{550,294},{686,314},{666,119},{758,251},{758,119},{850,119},
  {966,231},{834,323},{966,323},{966,415},
  {854,516},{762,384},{762,516},{670,516},{578,516},{486,516},{394,516},{302,516},{154,496},
  {266,656},{358,656},{450,656},{542,656},{634,656},{726,656},{818,656}
};

/* 地图装饰 */
typedef struct { float x,y,rx,ry; } Pond;
static const Pond PONDS[] = {{480,250,36,22},{1020,105,42,26}};
#define NPOND ((int)(sizeof(PONDS)/sizeof(PONDS[0])))
typedef struct { float x,y,r; } Deco;
static const Deco TREES[] = {{70,55,26},{150,45,24},{62,660,28},{112,625,24},
                             {1025,520,26},{1030,330,24},{312,690,26},{60,300,24}};
static const Deco ROCKS[] = {{130,680,14},{1030,630,16},{100,590,14},{990,55,14}};
static const Deco BUSHES[] = {{40,260,16},{1050,690,18},{52,420,16},{560,80,16}};
#define NTREE ((int)(sizeof(TREES)/sizeof(TREES[0])))
#define NROCK ((int)(sizeof(ROCKS)/sizeof(ROCKS[0])))
#define NBUSH ((int)(sizeof(BUSHES)/sizeof(BUSHES[0])))

/* 障碍类型 */
typedef struct { const char *name; float hp; unsigned int color; int gold; } ObsDef;
static const ObsDef OBSDEF[] = {
  {"巨石堆",210,0x9e9e9e,22},
  {"大树桩",300,0x5d4037,30},
  {"荆棘丛",165,0x2e7d32,18},
  {"水晶簇",250,0x7e57c2,26}
};
#define NOBSDEF ((int)(sizeof(OBSDEF)/sizeof(OBSDEF[0])))

/* 炮塔定义（已按金币从低到高排列） */
typedef struct {
  const char *name; int cost; float range,rate,dmg,slow,poison;
  int chain; unsigned int color; const char *desc;
} TowerDef;
static const TowerDef TOWERS[] = {
  {"瓶子炮",100,130,0.45f,11, 0, 0,0,0x4fc3f7,"射速快，单体攻击"},
  {"风扇炮",140,110,0.55f, 7, 0, 0,0,0xffb74d,"旋转攻击范围内所有怪物"},
  {"星星炮",170,170,0.90f,24,1.2f,0,0,0xffee58,"高伤害并减速目标"},
  {"冰霜塔",190,125,0.75f, 9,2.2f,0,0,0x81d4fa,"范围冻结，大幅减速"},
  {"毒藤塔",230,145,0.70f,12, 0,14,0,0xaed581,"剧毒攻击，持续掉血"},
  {"太阳炮",260,190,1.40f,42, 0, 0,0,0xff8a65,"范围灼烧，威力巨大"},
  {"闪电塔",300,160,1.15f,38, 0, 0,3,0xce93d8,"连锁闪电，同时打击多体"}
};
#define NTOWER ((int)(sizeof(TOWERS)/sizeof(TOWERS[0])))
#define T_BOTTLE 0
#define T_FAN 1
#define T_STAR 2
#define T_ICE 3
#define T_POISON 4
#define T_SUN 5
#define T_LIGHTNING 6

/* 怪物定义（13 种） */
typedef struct {
  const char *name; float hp,speed; int reward,dmg,siege; float atkInt,r,armor,shield;
  int fly,boss,splits; unsigned int color,dark;
} EnemyDef;
static const EnemyDef ENEMY[] = {
  {"紫豆怪", 105,56, 14,1, 3,1.6f,14,0,  0,0,0,0, 0x9b7ade,0x6a48b0},
  {"赤焰虫",  75,112,16,1, 2,1.4f,12,0,  0,0,0,0, 0xff6f60,0xc62828},
  {"铁甲龟",4000,34, 34,3,10,1.6f,19,0.22f,0,0,0,0, 0x9e8b7e,0x4e342e},
  {"飞飞虫",  85,92, 18,1, 2,1.4f,11,0,  0,1,0,0, 0x5ee7e7,0x00695c},
  {"盾卫兵", 520,50, 36,3, 7,1.6f,16,0.12f,420,0,0,0, 0xa7bcc7,0x37474f},
  {"果冻怪", 320,46, 26,2, 3,1.6f,16,0.08f,0,0,0,1, 0xb7e06a,0x558b2f},
  {"魔王",  8000,28,130,5,24,1.3f,25,0.30f,0,0,1,0, 0x66bb6a,0x1b5e20},
  {"暗影蝠",140,104,24,2, 3,1.4f,13,0.05f,0,1,0,0, 0x9575cd,0x4527a0},
  {"蘑菇怪",1300,38, 34,3, 9,1.6f,18,0.18f,0,0,0,0, 0xef9a9a,0xb71c1c},
  {"独眼巨人",4500,30,48,4,16,1.4f,21,0.20f,0,0,0,0, 0xa1887f,0x4e342e},
  {"幽灵",   240,96, 32,2, 5,1.3f,14,0.20f,0,1,0,0, 0xb39ddb,0x4527a0},
  {"钢甲虫",1500,40, 40,3,11,1.5f,17,0.30f,0,0,0,0, 0x78909c,0x263238},
  {"暴龙", 10000,24,150,6,28,1.2f,27,0.35f,0,0,1,0, 0x66bb6a,0x1b5e20}
};
#define NENEMY ((int)(sizeof(ENEMY)/sizeof(ENEMY[0])))
#define E_NORMAL 0
#define E_FAST 1
#define E_TANK 2
#define E_FLY 3
#define E_SHIELD 4
#define E_SPLIT 5
#define E_BOSS 6
#define E_BAT 7
#define E_MUSH 8
#define E_OGRE 9
#define E_GHOST 10
#define E_BEETLE 11
#define E_DINO 12

/* 每种怪物 3 套配色 */
typedef struct { unsigned int c,d; } Pair;
static const Pair VARIANT[NENEMY][3] = {
  {{0x9b7ade,0x6a48b0},{0x4fc3f7,0x1565c0},{0xf48fb1,0xad1457}},
  {{0xff6f60,0xc62828},{0xffb74d,0xe65100},{0xba68c8,0x6a1b9a}},
  {{0x9e8b7e,0x4e342e},{0x78909c,0x37474f},{0xa1887f,0x5d4037}},
  {{0x5ee7e7,0x00695c},{0xb39ddb,0x512da8},{0xffd180,0xef6c00}},
  {{0xa7bcc7,0x37474f},{0xb0bec5,0x455a64},{0xcfd8dc,0x546e7a}},
  {{0xb7e06a,0x558b2f},{0xffd54f,0xf9a825},{0xf8bbd0,0xc2185b}},
  {{0x66bb6a,0x1b5e20},{0x5c6bc0,0x283593},{0x8e24aa,0x4a148c}},
  {{0x9575cd,0x4527a0},{0x4db6ac,0x00695c},{0xef9a9a,0xb71c1c}},
  {{0xef9a9a,0xb71c1c},{0xffd54f,0xf57f17},{0xce93d8,0x6a1b9a}},
  {{0xa1887f,0x4e342e},{0x8d6e63,0x3e2723},{0xbcaaa4,0x5d4037}},
  {{0xb39ddb,0x4527a0},{0x80deea,0x005662},{0xf8bbd0,0x880e4f}},
  {{0x78909c,0x263238},{0x8d6e63,0x3e2723},{0x546e7a,0x1c2331}},
  {{0x66bb6a,0x1b5e20},{0xffb74d,0xe65100},{0x4dd0e1,0x006064}}
};

/* 萝卜装扮（身体 4 段渐变色） */
typedef struct { const char *id,*name; unsigned int c[4]; } OutfitDef;
static const OutfitDef OUTFITS[] = {
  {"classic","经典萝卜",{0xef8f2a,0xffb04a,0xff9a2e,0xe06b12}},
  {"chef","小厨师",{0xf5c26b,0xffe0a3,0xf7b955,0xd68910}},
  {"pirate","海盗船长",{0xc86b3c,0xf0a868,0xc9743c,0x9c4a1e}},
  {"princess","小公主",{0xf8a5c2,0xffd1e0,0xf48fb1,0xd81b60}},
  {"ninja","忍者萝卜",{0x546e7a,0x78909c,0x455a64,0x263238}},
  {"astro","宇航员",{0xb0bec5,0xeceff1,0x90a4ae,0x546e7a}},
  {"santa","圣诞萝卜",{0xd84315,0xff8a65,0xe64a19,0xbf360c}},
  {"frog","青蛙王子",{0x7cb342,0xaed581,0x8bc34a,0x558b2f}}
};
#define NOUTFIT ((int)(sizeof(OUTFITS)/sizeof(OUTFITS[0])))

/* ========================= 音效数据 ========================= */
/* wt: 0=sin 1=square 2=triangle 3=sawtooth */
typedef struct { float f,to,d,v,delay; int wt; } Note;
typedef struct { const Note *notes; int n; float gap; } Sfx;

#define D1(f,to,d,wt,v) {f,to,d,v,0,wt}
#define D2(f,to,d,wt,v,dl) {f,to,d,v,dl,wt}
static const Note N_NORMAL[]={D1(520,170,0.15f,1,0.045f)};
static const Note N_FAST[]={D1(780,1500,0.11f,3,0.038f)};
static const Note N_TANK[]={D1(160,60,0.26f,1,0.055f),D2(95,45,0.2f,2,0.04f,0.08f)};
static const Note N_FLY[]={D1(1250,420,0.13f,0,0.04f),D2(760,220,0.1f,0,0.03f,0.06f)};
static const Note N_SHIELD[]={D1(330,0,0.07f,1,0.05f),D2(220,85,0.16f,1,0.048f,0.07f)};
static const Note N_SPLIT[]={D1(620,900,0.08f,0,0.04f),D2(900,520,0.09f,0,0.038f,0.07f),D2(520,240,0.11f,0,0.032f,0.14f)};
static const Note N_BOSS[]={D1(190,48,0.45f,3,0.08f),D2(110,38,0.4f,1,0.05f,0.1f)};
static const Note N_BAT[]={D1(1400,300,0.13f,2,0.038f),D2(900,200,0.1f,2,0.03f,0.06f)};
static const Note N_MUSH[]={D1(430,160,0.19f,0,0.045f),D2(270,100,0.14f,2,0.035f,0.09f)};
static const Note N_OGRE[]={D1(140,55,0.3f,3,0.06f),D2(90,40,0.24f,1,0.045f,0.1f)};
static const Note N_GHOST[]={D1(900,220,0.28f,0,0.035f),D2(1350,300,0.2f,0,0.022f,0.06f)};
static const Note N_BEETLE[]={D1(420,120,0.09f,1,0.05f),D2(280,90,0.14f,1,0.04f,0.07f)};
static const Note N_DINO[]={D1(130,45,0.5f,3,0.085f),D2(210,60,0.38f,1,0.05f,0.08f),D2(90,35,0.3f,2,0.04f,0.18f)};
#define NA(a) a,(int)(sizeof(a)/sizeof(Note)),0
static const Sfx DEATH_SFX[NENEMY]={
  {NA(N_NORMAL)},{NA(N_FAST)},{NA(N_TANK)},{NA(N_FLY)},{NA(N_SHIELD)},{NA(N_SPLIT)},
  {NA(N_BOSS)},{NA(N_BAT)},{NA(N_MUSH)},{NA(N_OGRE)},{NA(N_GHOST)},{NA(N_BEETLE)},{NA(N_DINO)}
};
static const Note A_BOTTLE[]={D1(720,980,0.06f,2,0.030f)};
static const Note A_FAN[]={D1(250,430,0.10f,3,0.024f)};
static const Note A_STAR[]={D1(880,1320,0.08f,0,0.032f),D2(1320,0,0.06f,0,0.018f,0.05f)};
static const Note A_ICE[]={D1(1500,880,0.13f,0,0.026f),D2(1900,0,0.05f,2,0.016f,0.04f)};
static const Note A_POISON[]={D1(230,140,0.15f,0,0.034f)};
static const Note A_SUN[]={D1(170,80,0.26f,3,0.042f),D2(310,150,0.19f,2,0.024f,0.05f)};
static const Note A_LIGHT[]={D1(1200,220,0.07f,1,0.028f),D2(2100,400,0.05f,1,0.016f,0.03f)};
#define AA(a,g) a,(int)(sizeof(a)/sizeof(Note)),g
static const Sfx ATTACK_SFX[NTOWER]={
  {AA(A_BOTTLE,0.11f)},{AA(A_FAN,0.20f)},{AA(A_STAR,0.16f)},{AA(A_ICE,0.20f)},
  {AA(A_POISON,0.16f)},{AA(A_SUN,0.30f)},{AA(A_LIGHT,0.17f)}
};

/* ========================= 实体结构 ========================= */
typedef struct {
  int type; float x,y,hp,maxHp,hitFlash,phase; int slot,alive;
} Obstacle;

typedef struct {
  int slot,type,lv,hadTarget,alive;
  float x,y,cool,spin,aim,recoil,fireFlash,invested,pop,alert,phase;
  float hitFlash,hp,maxHp;
  struct Enemy *target;
  Obstacle *targetObs;
} Tower;

typedef struct {
  int type,alive,variant,atkSlot;
  float dist,scale,hp,maxHp,shield,shieldMax,speed;
  float slowT,poisonT,poisonDps,wob,hitFlash,hurt,dust,blink,blinkT,phase;
  float atkCool,atkAnim;
  unsigned int color,dark;
} Enemy;

typedef struct {
  int type,alive;
  float x,y,dmg,speed,slow,poison;
  Enemy *target;
  Obstacle *obstacle;
  float tx[8],ty[8]; int tn;
} Bullet;

typedef struct {
  int kind,alive; float x,y,x2,y2,t,dur,range; unsigned int color;
} Effect;

typedef struct {
  int kind,alive; float x,y,t,dur; char text[64]; unsigned int color;
} FloatText;

typedef struct { int type; float time; } SpawnItem;

typedef struct {
  int gold,carrotHp,wave,level,over,win,waveActive;
  float rewardMul;
  Tower *towers[NSLOTS];
  Obstacle obs[MAXOBS]; int obsN;
  Enemy enemies[MAXE];
  Bullet bullets[MAXB];
  Effect effects[MAXF];
  FloatText floats[MAXT];
  SpawnItem spawns[MAXS]; int spawnN,spawnIdx;
  float spawnTimer,hpMul;
  float nextWaveTimer,waveBanner,levelBanner,time,shake,carrotFlash;
} Game;

static Game G;

/* ========================= 全局状态 ========================= */
static int running=0, paused=0, speed=1, muted=0;
static int screen=0; /* 0=封面 1=选关 2=衣橱 3=游戏 4=结算 */
static int sel=-1, panelMode=0;      /* panelMode 0=主 1=更换 */
static int hoverSlot=-1;
static Vec2 mouseV={-999,-999};
static int outfitId=0;
static int wardrobePrev=0, wardrobePrevPaused=0;
static int bestStars[TOTAL_LEVELS+1];
static float lastDeathSfx=-9,lastHitSfx=0,lastAtkSfx[NTOWER];

/* 建造菜单 */
typedef struct { float x,y,r; int type; } MenuOpt;
typedef struct { int slot,n; MenuOpt opts[NTOWER]; } BuildMenu;
static BuildMenu menu; static int menuOpen=0;

/* 按钮（绘制时登记，点击时遍历） */
typedef struct { float x,y,w,h; int id,arg; } Btn;
static Btn btns[MAXBTN]; static int nBtn=0;
enum {
  B_OUTFIT,B_LEVEL,B_SPEED,B_PAUSE,B_MUTE,
  B_START,B_COVER_OUTFIT,
  B_LVCARD,B_LVBACK,
  B_OUTFIT_CARD,B_WD_DONE,
  B_NEXT,B_RESTART,B_ENDLEVEL,
  B_UP,B_SWAP,B_SELL,B_CLOSE,B_PANELBACK,B_PICK,B_BUILD
};
static void addBtn(float x,float y,float w,float h,int id,int arg){
  if(nBtn<MAXBTN){ btns[nBtn].x=x;btns[nBtn].y=y;btns[nBtn].w=w;btns[nBtn].h=h;btns[nBtn].id=id;btns[nBtn].arg=arg;nBtn++; }
}

/* 字体 */
static Font gFont;
static void textC(const char *s,float cx,float cy,float size,Color c);
static void textL(const char *s,float x,float y,float size,Color c);

/* ========================= 函数原型 ========================= */
static void updateHUD(void);
static void hidePanel(void);
static void showPanel(int idx);
static void beginGame(int level);
static void showLevelSelect(void);
static void endGame(int win);
static void beep(float freq,float dur,int wt,float vol);
static void tone(float freq,float dur,int wt,float vol,float delay,float slideTo);
static Enemy* spawnEnemy(int type,float hpMul,float atDist,float scale);
static void update(float dt);
static void addEffect(float x,float y,int kind,unsigned int color,float delay,float range,float x2,float y2);
static void addFloat(float x,float y,const char *text,unsigned int color,int kind);
static void damage(Enemy *e,float dmg,int dot,float slow,float poison);
static void playDeath(int type);
static void playAttack(int type);
static float pathTotal(void);
static Vec2 pathPoint(float d);
static Vec2 enemyPos(const Enemy *e);
static float towerStatsDmg(int type,int lv);
static float towerStatsRange(int type,int lv);
static float towerStatsRate(int type,int lv);
static float towerGrow(int lv);
static int towerHp(int type,int lv);
static int upCost(int type,int lv);
static int investedFor(int type,int lv);
static int sellValue(const Tower *t);
static Obstacle* obstacleAt(int slot);

/* ========================= 路径 / 数值工具 ========================= */
static float segLen[NPATH]; static float gPathTotal=0;
static void initPath(void){
  gPathTotal=0;
  for(int i=0;i<NPATH-1;i++){
    float dx=PATH[i+1].x-PATH[i].x,dy=PATH[i+1].y-PATH[i].y;
    segLen[i]=sqrtf(dx*dx+dy*dy); gPathTotal+=segLen[i];
  }
}
static float pathTotal(void){ return gPathTotal; }
static Vec2 pathPoint(float d){
  if(d<0)d=0;
  for(int i=0;i<NPATH-1;i++){
    if(d<=segLen[i]){
      float t=segLen[i]==0?0:d/segLen[i];
      Vec2 r={PATH[i].x+(PATH[i+1].x-PATH[i].x)*t,PATH[i].y+(PATH[i+1].y-PATH[i].y)*t};
      return r;
    }
    d-=segLen[i];
  }
  return PATH[NPATH-1];
}
static Vec2 enemyPos(const Enemy *e){
  Vec2 p=pathPoint(e->dist);
  if(ENEMY[e->type].fly) p.y-=26;
  return p;
}
static float towerStatsDmg(int type,int lv){ return roundf(TOWERS[type].dmg*1.9f*powf(1.75f,lv-1)); }
static float towerStatsRange(int type,int lv){ return TOWERS[type].range*1.25f+14*(lv-1); }
static float towerStatsRate(int type,int lv){ return TOWERS[type].rate*powf(0.9f,lv-1); }
static float towerGrow(int lv){ return 1+(lv-1)*0.14f; }
static int towerHp(int type,int lv){ return (int)roundf((800+TOWERS[type].cost*1.6f)*(1+(lv-1)*0.7f)); }
static int upCost(int type,int lv){
  static const float mul[3]={0.8f,1.15f,1.6f};
  float m=(lv>=1&&lv<=3)?mul[lv-1]:1.6f;
  return (int)roundf(TOWERS[type].cost*m);
}
static int investedFor(int type,int lv){
  int sum=TOWERS[type].cost;
  for(int i=1;i<lv;i++) sum+=upCost(type,i);
  return sum;
}
static int sellValue(const Tower *t){ return (int)floorf(t->invested*0.7f); }
static int startGold(int level){ return 920+(level-1)*210; }

/* ========================= 存档 ========================= */
static void loadSave(void){
  memset(bestStars,0,sizeof(bestStars)); outfitId=0;
  FILE *f=fopen("carrot_save.txt","r");
  if(f){
    char line[256];
    while(fgets(line,sizeof(line),f)){
      if(strncmp(line,"stars",5)==0){
        int lv,st; if(sscanf(line+5,"%d %d",&lv,&st)==2 && lv>=1 && lv<=TOTAL_LEVELS) bestStars[lv]=st;
      } else if(strncmp(line,"outfit",6)==0){
        int o; if(sscanf(line+6,"%d",&o)==1 && o>=0 && o<NOUTFIT) outfitId=o;
      }
    }
    fclose(f);
  }
}
static void writeSave(void){
  FILE *f=fopen("carrot_save.txt","w");
  if(!f)return;
  for(int i=1;i<=TOTAL_LEVELS;i++) if(bestStars[i]) fprintf(f,"stars %d %d\n",i,bestStars[i]);
  fprintf(f,"outfit %d\n",outfitId);
  fclose(f);
}
static void saveStars(int lv,int stars){
  if(stars>bestStars[lv]){ bestStars[lv]=stars; writeSave(); }
}
static int starsForHp(void){ return G.carrotHp>=9?3:(G.carrotHp>=6?2:1); }

/* ========================= 障碍生成 ========================= */
static Obstacle* obstacleAt(int slot){
  for(int i=0;i<G.obsN;i++) if(G.obs[i].alive && G.obs[i].slot==slot) return &G.obs[i];
  return NULL;
}
static void buildObstacles(int level){
  G.obsN=0;
  int count=level<2?9:(9+level/2>14?14:9+level/2);
  int seed=(level*9301+49297)%233280;
  #define RN (seed=(seed*9301+49297)%233280,(float)seed/233280.0f)
  int idx[NSLOTS]; for(int i=0;i<NSLOTS;i++)idx[i]=i;
  for(int i=NSLOTS-1;i>0;i--){ int j=(int)(RN*(i+1)); int t=idx[i];idx[i]=idx[j];idx[j]=t; }
  for(int k=0;k<count;k++){
    int slot=idx[k]; int type=(int)(RN*NOBSDEF); if(type>=NOBSDEF)type=NOBSDEF-1;
    float hp=OBSDEF[type].hp*(1+(level-1)*0.10f);
    Obstacle *o=&G.obs[G.obsN++];
    memset(o,0,sizeof(*o));
    o->slot=slot;o->type=type;o->x=SLOTS[slot].x;o->y=SLOTS[slot].y;
    o->hp=hp;o->maxHp=hp;o->phase=RN*6.28f;o->alive=1;
  }
  #undef RN
}

/* ========================= 新游戏 / 波次 ========================= */
static void newGame(int level){
  memset(&G,0,sizeof(G));
  G.gold=startGold(level); G.carrotHp=10; G.wave=0; G.level=level;
  G.rewardMul=1+(level-1)*0.40f;
  G.nextWaveTimer=2.5f; G.time=0;
  buildObstacles(level);
  sel=-1; panelMode=0; menuOpen=0; hoverSlot=-1;
  for(int i=0;i<NTOWER;i++) lastAtkSfx[i]=-9;
  lastDeathSfx=-9; lastHitSfx=0;
  updateHUD();
}

static void buildWave(int n){
  G.spawnN=0; G.spawnIdx=0; G.spawnTimer=0;
  float gapMul=1-(n-1)*0.004f-(G.level-1)*0.002f; if(gapMul<0.85f)gapMul=0.85f;
  float t=0;
  #define ADD(tp,gap,cnt) do{ \
    int _c=cnt; if(_c<1)_c=1; _c=(int)roundf(_c*(1+(n-1)*0.01f)); \
    float _g=(gap)*gapMul; \
    for(int _i=0;_i<_c&&G.spawnN<MAXS;_i++){ G.spawns[G.spawnN].type=(tp);G.spawns[G.spawnN].time=t;G.spawnN++;t+=_g; } \
  }while(0)
  G.hpMul=(1+(n-1)*0.26f)*(0.6f+(G.level-1)*0.24857f);
  if(n%5==0){
    ADD(E_SHIELD,0.85f,2+n/5); ADD(E_TANK,0.7f,1+n/4); ADD(E_NORMAL,0.45f,3+(int)(n*0.8f));
    ADD(E_SPLIT,0.9f,1+n/6); ADD(E_BAT,0.5f,1+n/8);
    if(n>=10)ADD(E_MUSH,1.1f,1+n/10); if(n>=10)ADD(E_BOSS,1.2f,1+n/10);
    if(n>=6)ADD(E_OGRE,1.2f,1+n/6); if(n>=8)ADD(E_BEETLE,1.0f,1+n/7);
    if(n>=12)ADD(E_GHOST,0.7f,1+n/9); if(n>=15)ADD(E_DINO,2.2f,1+(n-15)/3);
  } else {
    ADD(E_NORMAL,0.5f,5+(int)(n*0.7f));
    if(n>=3)ADD(E_FAST,0.35f,2+n/2); if(n>=4)ADD(E_FLY,0.55f,2+n/3);
    if(n>=6)ADD(E_TANK,0.9f,1+n/5); if(n>=7)ADD(E_SHIELD,0.9f,1+n/6);
    if(n>=8)ADD(E_BAT,0.45f,1+n/4); if(n>=9)ADD(E_SPLIT,0.9f,1+n/6);
    if(n>=10)ADD(E_MUSH,1.1f,1+n/8); if(n>=7)ADD(E_OGRE,1.3f,1+n/8);
    if(n>=9)ADD(E_BEETLE,0.9f,1+n/9); if(n>=11)ADD(E_GHOST,0.6f,1+n/10);
    if(n>=14)ADD(E_DINO,2.0f,1+(n-14)/5);
  }
  #undef ADD
  /* 按时间排序 */
  for(int i=1;i<G.spawnN;i++){
    SpawnItem key=G.spawns[i]; int j=i-1;
    while(j>=0&&G.spawns[j].time>key.time){ G.spawns[j+1]=G.spawns[j]; j--; }
    G.spawns[j+1]=key;
  }
}
static void startWave(void){
  G.wave++;
  buildWave(G.wave);
  G.waveActive=1; G.waveBanner=2.2f;
}

/* ========================= 实体分配 ========================= */
static Enemy* allocEnemy(void){
  for(int i=0;i<MAXE;i++) if(!G.enemies[i].alive){ memset(&G.enemies[i],0,sizeof(Enemy)); G.enemies[i].alive=1; return &G.enemies[i]; }
  return NULL;
}
static Bullet* allocBullet(void){
  for(int i=0;i<MAXB;i++) if(!G.bullets[i].alive){ memset(&G.bullets[i],0,sizeof(Bullet)); G.bullets[i].alive=1; return &G.bullets[i]; }
  return NULL;
}
static Effect* allocEffect(void){
  for(int i=0;i<MAXF;i++) if(!G.effects[i].alive){ memset(&G.effects[i],0,sizeof(Effect)); G.effects[i].alive=1; return &G.effects[i]; }
  return NULL;
}
static FloatText* allocFloat(void){
  for(int i=0;i<MAXT;i++) if(!G.floats[i].alive){ memset(&G.floats[i],0,sizeof(FloatText)); G.floats[i].alive=1; return &G.floats[i]; }
  return NULL;
}
static void addEffect(float x,float y,int kind,unsigned int color,float delay,float range,float x2,float y2){
  Effect *f=allocEffect(); if(!f)return;
  f->x=x;f->y=y;f->x2=x2;f->y2=y2;f->kind=kind;f->color=color;
  f->t=-delay;f->dur=(kind==0?0.55f:(kind==1?0.16f:0.4f));f->range=range;
}
static void addFloat(float x,float y,const char *text,unsigned int color,int kind){
  FloatText *f=allocFloat(); if(!f)return;
  f->x=x;f->y=y;f->color=color;f->kind=kind;f->t=0;f->dur=(kind==0?0.65f:1.0f);
  snprintf(f->text,sizeof(f->text),"%s",text);
}
/* effect kind: 0 flame 1 bolt 2 ring 3 spark 4 hit 5 muzzle 6 puff 7 dust 8 slash */
static void fx(float x,float y,int kind,unsigned int color,float delay,float range,float x2,float y2){
  int k=0;
  switch(kind){
    case 0:k=0;break; case 1:k=1;break; case 2:k=2;break; case 3:k=3;break;
    case 4:k=4;break; case 5:k=5;break; case 6:k=6;break; case 7:k=7;break; case 8:k=8;break;
  }
  addEffect(x,y,k,color,delay,range,x2,y2);
}
/* float kind: 0 dmg 1 gold 2 msg */
static void flt(float x,float y,const char *t,unsigned int c,int kind){
  int k=kind==0?0:(kind==1?1:2);
  addFloat(x,y,t,c,k);
}

static Enemy* spawnEnemy(int type,float hpMul,float atDist,float scale){
  Enemy *e=allocEnemy(); if(!e)return NULL;
  int variant=(int)(frnd()*3); if(variant>2)variant=2;
  Pair pal=VARIANT[type][variant];
  const EnemyDef *d=&ENEMY[type];
  memset(e,0,sizeof(*e)); e->alive=1;
  e->type=type;e->dist=atDist;e->scale=scale;e->variant=variant;
  e->color=pal.c;e->dark=pal.d;
  e->hp=d->hp*hpMul*scale; e->maxHp=e->hp;
  e->shield=d->shield?d->shield*hpMul*scale:0; e->shieldMax=e->shield;
  float sp=d->speed*fminf(1+(G.wave-1)*0.02f+(G.level-1)*0.025f,1.55f)*(scale<1?1.18f:1);
  e->speed=sp;
  e->wob=frnd()*6.28f;e->blink=1+frnd()*4;e->dust=frnd()*0.3f;e->phase=frnd()*6.28f;
  e->atkCool=0.4f+frnd()*0.5f;e->atkSlot=-1;
  return e;
}

/* ========================= 程序化音效 ========================= */
/* 临时声音池：生成 PCM -> Sound -> 播放 -> 到期卸载 */
typedef struct { Sound s; int used; double expire; } TSound;
static TSound tsounds[96];
static double audioNow(void){ return (double)clock()/CLOCKS_PER_SEC; }

static void tone(float freq,float dur,int wt,float vol,float delay,float slideTo){
  if(muted||!IsAudioDeviceReady())return;
  int sr=44100;
  int total=(int)((delay+dur+0.02f)*sr); if(total<1)total=1;
  short *buf=(short*)malloc((size_t)total*sizeof(short));
  if(!buf)return;
  float phase=0;
  for(int i=0;i<total;i++){
    float t=(float)i/sr;
    if(t<delay){ buf[i]=0; continue; }
    float lt=t-delay;
    float f=freq;
    if(slideTo>0){
      float k=clampf(lt/dur,0,1);
      f=freq*powf(slideTo/freq,k); if(f<20)f=20;
    }
    phase+=f/sr; if(phase>=1)phase-=1;
    float s;
    switch(wt){
      case 1: s=phase<0.5f?1:-1; break;
      case 2: s=1-4*fabsf(phase-0.5f); break;
      case 3: s=2*phase-1; break;
      default: s=sinf(phase*2*PI); break;
    }
    float env;
    float atk=fminf(0.012f,dur*0.25f);
    if(lt<atk) env=0.0001f+(vol-0.0001f)*(lt/atk);
    else env=vol*powf(0.0001f/vol,clampf((lt-atk)/(dur-atk),0,1));
    buf[i]=(short)(clampf(s*env,-1,1)*32767);
  }
  Wave w={0}; w.frameCount=total; w.sampleRate=sr; w.sampleSize=16; w.channels=1; w.data=buf;
  Sound snd=LoadSoundFromWave(w);
  free(buf);
  /* 找空闲/过期槽 */
  double now=audioNow(); int slot=-1;
  for(int i=0;i<96;i++) if(!tsounds[i].used){slot=i;break;}
  if(slot<0){ for(int i=0;i<96;i++) if(tsounds[i].expire<now){ UnloadSound(tsounds[i].s);tsounds[i].used=0;slot=i;break; } }
  if(slot<0)slot=0;
  if(tsounds[slot].used){ UnloadSound(tsounds[slot].s); }
  tsounds[slot].s=snd;tsounds[slot].used=1;tsounds[slot].expire=now+delay+dur+0.3;
  PlaySound(snd);
}
static void beep(float freq,float dur,int wt,float vol){ tone(freq,dur,wt,vol,0,0); }
static void playDeath(int type){
  double now=audioNow();
  if(type!=E_BOSS&&type!=E_DINO && now-lastDeathSfx<0.025)return;
  lastDeathSfx=now;
  const Sfx *s=&DEATH_SFX[type];
  for(int i=0;i<s->n;i++){ const Note*n=&s->notes[i]; tone(n->f,n->d,n->wt,n->v,n->delay,n->to); }
}
static void playAttack(int type){
  const Sfx *s=&ATTACK_SFX[type];
  double now=audioNow();
  if(now-lastAtkSfx[type]<s->gap)return;
  lastAtkSfx[type]=now;
  for(int i=0;i<s->n;i++){ const Note*n=&s->notes[i]; tone(n->f,n->d,n->wt,n->v,n->delay,n->to); }
}
static void audioCleanup(void){
  double now=audioNow();
  for(int i=0;i<96;i++) if(tsounds[i].used&&tsounds[i].expire<now){ UnloadSound(tsounds[i].s);tsounds[i].used=0; }
}

/* ========================= 伤害逻辑 ========================= */
static void hitSfx(int big){
  double now=audioNow();
  if(now-lastHitSfx<0.035)return;
  lastHitSfx=now;
  beep(big?150+frnd()*40:520+frnd()*260,big?0.06f:0.035f,1,big?0.035f:0.02f);
}
static void damage(Enemy *e,float dmg,int dot,float slow,float poison){
  if(!e||!e->alive)return;
  const EnemyDef *d=&ENEMY[e->type];
  float raw=dot?dmg:dmg*(1-(d->armor));
  float toHp=raw;
  if(e->shield>0&&!dot){
    float ab=fminf(e->shield,raw);
    e->shield-=ab;toHp-=ab;
    if(ab>0){ char tmp[32];snprintf(tmp,sizeof(tmp),"%d",(int)roundf(ab)); flt(enemyPos(e).x,enemyPos(e).y-30,tmp,0x4dd0e1,0); }
  }
  e->hp-=toHp;
  if(!dot){e->hitFlash=1;e->hurt=1;}
  if(slow>0&&e->slowT<slow)e->slowT=slow;
  if(poison>0){ if(e->poisonT<3)e->poisonT=3; if(e->poisonDps<poison)e->poisonDps=poison; }
  if(toHp>0&&!dot){
    char tmp[32];snprintf(tmp,sizeof(tmp),"%d",(int)roundf(toHp));
    flt(enemyPos(e).x+(frnd()*10-5),enemyPos(e).y-24,tmp,d->shield?0xb3e5fc:0xffffff,0);
    hitSfx(d->boss||e->type==E_TANK);
  }
  if(e->hp<=0){
    e->alive=0;
    Vec2 p=enemyPos(e);
    int rw=(int)roundf(d->reward*e->scale*G.rewardMul);
    G.gold+=rw;
    char tmp[48];snprintf(tmp,sizeof(tmp),"+%d",rw); flt(p.x,p.y-14,tmp,0xffe082,1);
    fx(p.x,p.y,6,e->color,0,d->r*1.8f,0,0);
    fx(p.x,p.y,3,e->color,0,34,0,0);
    playDeath(e->type);
    if(d->boss){ if(G.shake<10)G.shake=10; fx(p.x,p.y,2,0xffca28,0,80,0,0); }
    if(d->splits){
      float ch=fmaxf(8,e->maxHp*0.32f);
      for(int k=0;k<2;k++){
        Enemy *c=spawnEnemy(E_NORMAL,1,e->dist+(k?9:-9),0.62f);
        if(c){ c->hp=c->maxHp=ch;c->shield=0;c->shieldMax=0; }
      }
      flt(p.x,p.y-34,"分裂!",0xaed581,0);
    }
    updateHUD();
  }
}
static void damageObstacle(Obstacle *o,float dmg){
  if(dmg<=0||!o||!o->alive)return;
  o->hp-=dmg;o->hitFlash=1;
  if(o->hp>0){
    char tmp[32];snprintf(tmp,sizeof(tmp),"%d",(int)roundf(dmg));
    flt(o->x+(frnd()*10-5),o->y-38,tmp,0xffd180,0);
    fx(o->x,o->y-12,4,0xcfd8dc,0,16,0,0);
    if(frnd()<0.4f)beep(180+frnd()*90,0.04f,1,0.016f);
    return;
  }
  o->alive=0;
  unsigned int col=OBSDEF[o->type].color;
  fx(o->x,o->y-12,6,col,0,38,0,0);
  fx(o->x,o->y-12,2,0xa5d6a7,0,52,0,0);
  for(int k=0;k<5;k++)fx(o->x+(frnd()*44-22),o->y-12,3,col,0,18,0,0);
  G.gold+=OBSDEF[o->type].gold;
  char tmp[48];snprintf(tmp,sizeof(tmp),"障碍清除 +%d",OBSDEF[o->type].gold);
  flt(o->x,o->y-42,tmp,0xa5d6a7,2);
  flt(o->x,o->y-64,"槽位已解锁!",0xfff59d,2);
  beep(520,0.09f,2,0.05f); tone(780,0.13f,0,0.04f,0.07f,0);
  if(menuOpen&&menu.slot==o->slot)menuOpen=0;
  if(sel>=0&&G.towers[sel]&&G.towers[sel]->slot==o->slot)hidePanel();
  updateHUD();
}
static void damageArea(float cx,float cy,float range,float dmg,float slow,float poison){
  for(int i=0;i<MAXE;i++){
    Enemy *e=&G.enemies[i]; if(!e->alive)continue;
    Vec2 p=enemyPos(e);
    if(dist2(p.x,p.y,cx,cy)<=range*range) damage(e,dmg,0,slow,poison);
  }
}
static void damageObsArea(float cx,float cy,float range,float dmg){
  for(int i=0;i<G.obsN;i++){
    Obstacle *o=&G.obs[i]; if(!o->alive)continue;
    if(dist2(o->x,o->y,cx,cy)<=range*range)damageObstacle(o,dmg);
  }
}
static void damageTower(int idx,float dmg){
  if(idx<0||idx>=NSLOTS)return;
  Tower *t=G.towers[idx]; if(!t||dmg<=0)return;
  t->hp-=dmg;t->hitFlash=1;
  if(t->hp>0)return;
  float x=t->x,y=t->y-10;
  fx(x,y,0,0xff8a65,0,70,0,0);fx(x,y,2,0xff7043,0,54,0,0);fx(x,y,6,0xbdbdbd,0,30,0,0);
  flt(x,y-34,"炮塔被摧毁!",0xff5252,2);
  beep(120,0.32f,3,0.085f);
  if(G.shake<6)G.shake=6;
  free(t);G.towers[idx]=NULL;
  if(sel==idx)hidePanel();
  if(menuOpen&&menu.slot==idx)menuOpen=0;
  updateHUD();
}

/* ========================= 建造 / 升级 / 换塔 / 出售 ========================= */
static void buildTower(int idx,int type){
  if(idx<0||idx>=NSLOTS)return;
  if(obstacleAt(idx)){ flt(SLOTS[idx].x,SLOTS[idx].y-40,"障碍未清除",0xff5252,2);beep(160,0.1f,1,0.05f);return; }
  int c=TOWERS[type].cost;
  if(G.gold<c){ flt(SLOTS[idx].x,SLOTS[idx].y-40,"金币不足",0xff5252,2);beep(160,0.1f,1,0.05f);updateHUD();return; }
  G.gold-=c;
  Tower *t=(Tower*)calloc(1,sizeof(Tower));
  t->slot=idx;t->x=SLOTS[idx].x;t->y=SLOTS[idx].y;t->type=type;t->lv=1;
  t->cool=0;t->spin=0;t->aim=-PI/2;t->recoil=0;t->fireFlash=0;t->invested=c;
  t->pop=1;t->alert=0;t->phase=frnd()*6.28f;t->hadTarget=0;
  t->hp=towerHp(type,1);t->maxHp=t->hp;t->alive=1;
  G.towers[idx]=t;
  fx(SLOTS[idx].x,SLOTS[idx].y,2,TOWERS[type].color,0,46,0,0);
  char tmp[48];snprintf(tmp,sizeof(tmp),"Lv.1 伤害 %d",(int)towerStatsDmg(type,1));
  flt(SLOTS[idx].x,SLOTS[idx].y-34,tmp,0xcfd8dc,1);
  beep(660,0.08f,2,0.06f);
  updateHUD();showPanel(idx);
}
static void upgradeTower(int idx){
  if(idx<0||idx>=NSLOTS)return;
  Tower *t=G.towers[idx]; if(!t)return;
  if(t->lv>=MAXLV){ flt(t->x,t->y-40,"已达满级",0xb0bec5,2);return; }
  int c=upCost(t->type,t->lv);
  if(G.gold<c){ flt(t->x,t->y-40,"金币不足",0xff5252,2);beep(160,0.1f,1,0.05f);return; }
  G.gold-=c;t->lv++;t->invested+=c;t->pop=1;
  int oldMax=t->maxHp; t->maxHp=towerHp(t->type,t->lv); t->hp=fminf(t->maxHp,t->hp+(t->maxHp-oldMax));
  fx(t->x,t->y,2,0xa5d6a7,0,64,0,0);fx(t->x,t->y,3,0xfff59d,0,32,0,0);
  char tmp[48];snprintf(tmp,sizeof(tmp),"Lv.%d · 伤害 %d",t->lv,(int)towerStatsDmg(t->type,t->lv));
  flt(t->x,t->y-42,tmp,0xa5d6a7,1);
  beep(880,0.1f,2,0.06f);updateHUD();
  if(sel==idx)showPanel(idx);
}
static int swapCost(const Tower *t,int toType){
  return investedFor(toType,t->lv)-sellValue(t);
}
static void swapTower(int idx,int toType){
  if(idx<0||idx>=NSLOTS)return;
  Tower *t=G.towers[idx]; if(!t||toType<0||toType>=NTOWER||t->type==toType)return;
  int diff=swapCost(t,toType);
  if(diff>G.gold){ flt(t->x,t->y-40,"金币不足",0xff5252,2);beep(160,0.1f,1,0.05f);return; }
  G.gold-=diff;
  float hpR=t->maxHp>0?t->hp/t->maxHp:1;
  t->type=toType;t->invested=investedFor(toType,t->lv);
  t->maxHp=towerHp(toType,t->lv);t->hp=fmaxf(1,roundf(t->maxHp*hpR));
  t->cool=0;t->recoil=0;t->aim=-PI/2;t->pop=1;
  fx(t->x,t->y,2,TOWERS[toType].color,0,58,0,0);fx(t->x,t->y,6,0xffffff,0,26,0,0);
  char tmp[64];snprintf(tmp,sizeof(tmp),"换装 %s",TOWERS[toType].name);
  flt(t->x,t->y-42,tmp,0x90caf9,1);
  beep(520,0.1f,2,0.06f);updateHUD();
  if(sel==idx)showPanel(idx);
}
static void sellTower(int idx){
  if(idx<0||idx>=NSLOTS)return;
  Tower *t=G.towers[idx]; if(!t)return;
  int v=sellValue(t);
  G.gold+=v;
  char tmp[48];snprintf(tmp,sizeof(tmp),"+%d 金币",v);flt(t->x,t->y-36,tmp,0xffe082,1);
  fx(t->x,t->y,6,0xbdbdbd,0,26,0,0);
  free(t);G.towers[idx]=NULL;
  beep(440,0.1f,0,0.05f);updateHUD();
  if(sel==idx)hidePanel();
}

/* ========================= 更新逻辑 ========================= */
static void update(float dt){
  G.time+=dt;
  if(G.waveBanner>0)G.waveBanner-=dt;
  if(G.levelBanner>0)G.levelBanner-=dt;
  if(G.shake>0)G.shake=fmaxf(0,G.shake-dt*26);
  if(G.carrotFlash>0)G.carrotFlash-=dt;
  for(int i=0;i<G.obsN;i++) if(G.obs[i].hitFlash>0)G.obs[i].hitFlash=fmaxf(0,G.obs[i].hitFlash-dt*4);

  /* 出怪 */
  if(G.waveActive){
    G.spawnTimer+=dt;
    while(G.spawnIdx<G.spawnN&&G.spawns[G.spawnIdx].time<=G.spawnTimer){
      SpawnItem*s=&G.spawns[G.spawnIdx++]; spawnEnemy(s->type,G.hpMul,0,1);
    }
    int any=0; for(int i=0;i<MAXE;i++) if(G.enemies[i].alive){any=1;break;}
    if(G.spawnIdx>=G.spawnN&&!any){
      G.waveActive=0;
      int bonus=(int)(40+G.wave*8+G.level*15);
      G.gold+=bonus;
      char tmp[48];snprintf(tmp,sizeof(tmp),"+%d 金币",bonus);
      flt(CARROT.x-30,CARROT.y-80,tmp,0xffd54f,1);
      if(G.wave>=WAVES_PER_LEVEL){ saveStars(G.level,starsForHp()); endGame(1); return; }
      G.nextWaveTimer=3;
    }
  } else if(!G.over){
    G.nextWaveTimer-=dt;
    if(G.nextWaveTimer<=0)startWave();
  }

  /* 怪物 */
  for(int i=0;i<MAXE;i++){
    Enemy *e=&G.enemies[i]; if(!e->alive)continue;
    if(e->slowT>0)e->slowT-=dt;
    if(e->hitFlash>0)e->hitFlash-=dt*6;
    if(e->hurt>0)e->hurt-=dt*2.6;
    e->blink-=dt; if(e->blink<=0){e->blinkT=0.13f;e->blink=2+frnd()*4;}
    if(e->blinkT>0)e->blinkT-=dt;
    if(!ENEMY[e->type].fly&&e->dist>12&&e->dist<gPathTotal-40){
      e->dust-=dt;
      if(e->dust<=0){
        e->dust=0.3f+frnd()*0.28f;
        Vec2 pp=enemyPos(e);
        fx(pp.x-6+frnd()*12,pp.y+ENEMY[e->type].r*e->scale*0.8f,7,0xe8d8b0,0,9,0,0);
      }
    }
    if(e->poisonT>0&&e->alive){
      e->poisonT-=dt; damage(e,e->poisonDps*dt,1,0,0);
      if(frnd()<dt*2.5f&&e->alive){Vec2 p=enemyPos(e);flt(p.x+8,p.y-16,"☠",0xaed581,0);}
    }
    if(!e->alive)continue;
    int hold=0;
    if(e->atkAnim>0)e->atkAnim=fmaxf(0,e->atkAnim-dt*2.6f);
    if(G.wave>=10){
      if(e->atkCool>0)e->atkCool-=dt;
      Vec2 pp=enemyPos(e); const EnemyDef*df=&ENEMY[e->type];
      float reach=(df->fly?80:68)+df->r*e->scale*0.3f;
      Tower *target=NULL;
      if(e->atkSlot>=0&&e->atkSlot<NSLOTS&&G.towers[e->atkSlot]){
        Tower *tt=G.towers[e->atkSlot];
        if(sqrtf(dist2(pp.x,pp.y,tt->x,tt->y-8))>reach+14){ e->atkSlot=-1; }
        else target=tt;
      }
      if(!target){
        float bd=1e9f;
        for(int k=0;k<NSLOTS;k++){
          Tower *t=G.towers[k]; if(!t)continue;
          float d=sqrtf(dist2(pp.x,pp.y,t->x,t->y-8));
          if(d<reach&&d<bd){bd=d;target=t;e->atkSlot=k;}
        }
        if(!target)e->atkSlot=-1;
      }
      if(target){
        hold=1;
        if(e->atkCool<=0){
          int dmg=(int)roundf(df->siege*(1+(G.level-1)*0.07f));
          damageTower(e->atkSlot,dmg);
          e->atkCool=df->atkInt*(0.9f+frnd()*0.2f);e->atkAnim=1;
          fx(target->x,target->y-9,4,0xff8a80,0,18,0,0);
          char tmp[32];snprintf(tmp,sizeof(tmp),"-%d",dmg);
          flt(target->x+(frnd()*10-5),target->y-26,tmp,0xff8a80,0);
          if(frnd()<0.32f)beep(220+frnd()*70,0.05f,1,0.014f);
        }
      }
    }
    if(hold)e->dist+=e->speed*0.45f*(e->slowT>0?0.52f:1)*dt;
    else e->dist+=e->speed*(e->slowT>0?0.52f:1)*dt;
    e->wob+=dt*6;
    if(e->dist>=gPathTotal){
      const EnemyDef*d=&ENEMY[e->type];
      G.carrotHp-=d->dmg;e->alive=0;
      if(G.shake<9)G.shake=9;G.carrotFlash=0.35f;
      beep(170,0.18f,3,0.09f);
      fx(CARROT.x,CARROT.y-10,0,0xef5350,0,90,0,0);
      char tmp[32];snprintf(tmp,sizeof(tmp),"-%d",d->dmg);
      flt(CARROT.x,CARROT.y-70,tmp,0xff5252,2);
      if(G.carrotHp<=0){G.carrotHp=0;endGame(0);return;}
      updateHUD();
    }
  }

  /* 炮塔 */
  for(int i=0;i<NSLOTS;i++){
    Tower *t=G.towers[i]; if(!t)continue;
    t->cool-=dt;
    if(t->fireFlash>0)t->fireFlash-=dt;
    if(t->hitFlash>0)t->hitFlash=fmaxf(0,t->hitFlash-dt*4);
    if(t->pop>0)t->pop=fmaxf(0,t->pop-dt*2.6f);
    if(t->alert>0)t->alert=fmaxf(0,t->alert-dt*1.2f);
    t->recoil=fmaxf(0,t->recoil-dt*5.5f);
    t->spin+=(t->fireFlash>0?22:2.2f)*dt;

    float stD=towerStatsDmg(t->type,t->lv),stR=towerStatsRange(t->type,t->lv),stRate=towerStatsRate(t->type,t->lv);
    Enemy *target=NULL; float best=-1;
    for(int k=0;k<MAXE;k++){
      Enemy *e=&G.enemies[k]; if(!e->alive)continue;
      Vec2 p=enemyPos(e);
      float d2=dist2(p.x,p.y,t->x,t->y-8);
      if(d2<=stR*stR&&e->dist>best){best=e->dist;target=e;}
    }
    Obstacle *targetObs=NULL;
    if(!target){
      float bd=1e9f;
      for(int k=0;k<G.obsN;k++){
        Obstacle *o=&G.obs[k]; if(!o->alive)continue;
        float d2=dist2(o->x,o->y,t->x,t->y-8);
        if(d2<=stR*stR&&d2<bd){bd=d2;targetObs=o;}
      }
    }
    t->target=target;t->targetObs=targetObs;
    if((target||targetObs)&&!t->hadTarget)t->alert=1;
    t->hadTarget=!!(target||targetObs);
    if(!target&&!targetObs)continue;

    Vec2 p;
    if(target)p=enemyPos(target); else {p.x=targetObs->x;p.y=targetObs->y-14;}
    float want=atan2f(p.y-(t->y-8),p.x-t->x);
    float diff=fmodf(want-t->aim+PI*3,2*PI)-PI;
    t->aim+=diff*fminf(1,dt*14);
    if(t->cool>0)continue;
    t->cool=stRate;t->recoil=1;t->fireFlash=0.13f;
    float muzzle=30*towerGrow(t->lv);
    float mx=t->x+cosf(t->aim)*muzzle,my=t->y-8+sinf(t->aim)*muzzle;

    int tp=t->type;
    if(tp==T_BOTTLE||tp==T_STAR||tp==T_POISON){
      Bullet *b=allocBullet();
      if(b){
        b->type=tp;b->x=mx;b->y=my;b->target=target;b->obstacle=targetObs;b->dmg=stD;
        b->speed=tp==T_BOTTLE?560:(tp==T_STAR?360:300);
        b->slow=tp==T_STAR?TOWERS[T_STAR].slow:0;
        b->poison=tp==T_POISON?TOWERS[T_POISON].poison*(1+(t->lv-1)*0.35f):0;
        b->tn=0;
      }
      fx(mx,my,5,TOWERS[tp].color,0,16,0,0);
      playAttack(tp);
      if(G.shake<1.6f)G.shake=1.6f;
    } else if(tp==T_FAN){
      damageArea(t->x,t->y-8,stR,stD,0,0);damageObsArea(t->x,t->y-8,stR,stD);
      fx(t->x,t->y-8,8,0xffd180,0,stR,0,0);
      fx(t->x,t->y-8,2,0xffb74d,0,stR,0,0);
      playAttack(tp);if(G.shake<2.2f)G.shake=2.2f;
    } else if(tp==T_SUN){
      damageArea(t->x,t->y-8,stR,stD,0,0);damageObsArea(t->x,t->y-8,stR,stD);
      fx(t->x,t->y-8,0,0xffb300,0,stR,0,0);
      fx(t->x,t->y-8,2,0xff7043,0,stR,0,0);
      fx(t->x,t->y-8,2,0xffe082,0.12f,stR*0.7f,0,0);
      playAttack(tp);if(G.shake<4.5f)G.shake=4.5f;
    } else if(tp==T_ICE){
      damageArea(t->x,t->y-8,stR,stD,TOWERS[T_ICE].slow,0);damageObsArea(t->x,t->y-8,stR,stD);
      fx(t->x,t->y-8,2,0xb3e5fc,0,stR,0,0);
      fx(t->x,t->y-8,3,0xe1f5fe,0,26,0,0);
      playAttack(tp);if(G.shake<1.2f)G.shake=1.2f;
    } else if(tp==T_LIGHTNING){
      int chain=TOWERS[T_LIGHTNING].chain+(t->lv>=3?1:0);
      Enemy *hit[32];int nh=0;
      Enemy *cur=target;float fx0=mx,fy0=my;
      if(targetObs){
        fx(fx0,fy0,1,TOWERS[T_LIGHTNING].color,0,0,targetObs->x,targetObs->y-14);
        damageObstacle(targetObs,stD);
        fx0=targetObs->x;fy0=targetObs->y-14;
      }
      for(int c=0;c<chain&&cur;c++){
        Vec2 cp=enemyPos(cur);
        fx(fx0,fy0,1,TOWERS[T_LIGHTNING].color,0,0,cp.x,cp.y);
        damage(cur,roundf(stD*powf(0.72f,c)),0,0,0);
        if(nh<32)hit[nh++]=cur;
        fx0=cp.x;fy0=cp.y;
        Enemy *next=NULL;float nd=120*120;
        for(int k=0;k<MAXE;k++){
          Enemy *e=&G.enemies[k];if(!e->alive)continue;
          int in=0;for(int q=0;q<nh;q++)if(hit[q]==e){in=1;break;}
          if(in)continue;
          Vec2 ep=enemyPos(e);float dd=dist2(ep.x,ep.y,cp.x,cp.y);
          if(dd<nd){nd=dd;next=e;}
        }
        cur=next;
      }
      fx(mx,my,5,0xe1bee7,0,16,0,0);
      playAttack(tp);if(G.shake<2.4f)G.shake=2.4f;
    }
  }

  /* 子弹 */
  for(int i=0;i<MAXB;i++){
    Bullet *b=&G.bullets[i]; if(!b->alive)continue;
    if(b->obstacle){ if(!b->obstacle->alive){b->alive=0;continue;} }
    else if(!b->target||!b->target->alive){b->alive=0;continue;}
    Vec2 p;
    if(b->obstacle){p.x=b->obstacle->x;p.y=b->obstacle->y-14;}
    else p=enemyPos(b->target);
    float dx=p.x-b->x,dy=p.y-b->y,d=sqrtf(dx*dx+dy*dy);
    float step=b->speed*dt;
    if(b->tn<8){b->tx[b->tn]=b->x;b->ty[b->tn]=b->y;b->tn++;}
    if(b->tn>7)for(int k=0;k<7;k++){b->tx[k]=b->tx[k+1];b->ty[k]=b->ty[k+1];} if(b->tn>7)b->tn=7;
    if(d<=step+6){
      if(b->obstacle)damageObstacle(b->obstacle,b->dmg);
      else damage(b->target,b->dmg,0,b->slow,b->poison);
      fx(p.x,p.y,3,b->type==T_BOTTLE?0x81d4fa:(b->type==T_POISON?0xaed581:0xfff176),0,26,0,0);
      fx(p.x,p.y,4,b->type==T_BOTTLE?0x4fc3f7:(b->type==T_POISON?0x7cb342:0xffee58),0,20,0,0);
      b->alive=0;
    } else { b->x+=dx/d*step;b->y+=dy/d*step; }
  }

  /* 特效 / 飘字 */
  for(int i=0;i<MAXF;i++){ Effect*f=&G.effects[i];if(!f->alive)continue;f->t+=dt;if(f->t>f->dur)f->alive=0; }
  for(int i=0;i<MAXT;i++){ FloatText*f=&G.floats[i];if(!f->alive)continue;f->t+=dt;f->y-=(f->kind==0?42:26)*dt;if(f->t>f->dur)f->alive=0; }
}

/* ========================= 结算 / 面板状态 ========================= */
static void hidePanel(void){ sel=-1;panelMode=0; }
static void showPanel(int idx){ menuOpen=0;sel=idx;panelMode=0; }
static void endGame(int win){
  G.over=1;G.win=win;running=0;menuOpen=0;hidePanel();
  if(win){ saveStars(G.level,starsForHp()); }
  screen=4;
  beep(win?660:200,0.4f,win?0:3,0.08f);
}
static void beginGame(int level){
  newGame(level);menuOpen=0;running=1;paused=0;screen=3;
}
static void showLevelSelect(void){
  running=0;paused=0;menuOpen=0;hidePanel();screen=1;
}
static void updateHUD(void){ /* HUD 在绘制阶段直接读取 G，无需 DOM */ }

/* ============================================================================
 *  绘制系统
 * ========================================================================== */
/* --- Canvas 风格绘制辅助（基于 raylib / rlgl） --- */
static void fillPoly(const Vec2 *p,int n,Color c){
  if(n<3)return;
  rlBegin(RL_TRIANGLE_FAN);
  rlColor4ub(c.r,c.g,c.b,c.a);
  for(int i=0;i<n;i++) rlVertex2f(p[i].x,p[i].y);
  rlEnd();
}
static void strokePoly(const Vec2 *p,int n,float w,Color c){
  for(int i=0;i<n-1;i++) DrawLineEx(p[i],p[i+1],w,c);
}
static void dashedCircle(float cx,float cy,float r,Color c,float dash,float gap,float w){
  float per=dash+gap,circum=2*PI*r;
  int seg=(int)(circum/per); if(seg<1)seg=1;
  float step=2*PI/seg;
  float arc=dash/r; /* 弧度 */
  for(int i=0;i<seg;i++){
    float s=i*step;
    ringLine(cx,cy,r,c,w,s,s+arc);
  }
}
static void ringLine(float cx,float cy,float r,Color c,float w,float a0,float a1){
  DrawRing((Vec2){cx,cy},r-w/2,r+w/2,a0*R2D,a1*R2D,48,c);
}
/* 二次贝塞尔采样（返回点数） */
static int quadPts(Vec2 p0,Vec2 p1,Vec2 p2,Vec2 *out,int n){
  for(int i=0;i<n;i++){
    float t=(float)i/(n-1),u=1-t;
    out[i].x=u*u*p0.x+2*u*t*p1.x+t*t*p2.x;
    out[i].y=u*u*p0.y+2*u*t*p1.y+t*t*p2.y;
  }
  return n;
}
static void quadStroke(Vec2 p0,Vec2 p1,Vec2 p2,float w,Color c){
  Vec2 pts[12]; quadPts(p0,p1,p2,pts,12); strokePoly(pts,12,w,c);
}
static void glow(float x,float y,float r,unsigned int hex,float a){
  BeginBlendMode(BLEND_ADDITIVE);
  DrawCircleGradient((int)x,(int)y,r,A(hex,0.55f*a),A(hex,0));
  EndBlendMode();
}
/* 颜色插值 */
static Color lerpC(Color a,Color b,float t){
  return (Color){(unsigned char)(a.r+(b.r-a.r)*t),(unsigned char)(a.g+(b.g-a.g)*t),
                 (unsigned char)(a.b+(b.b-a.b)*t),(unsigned char)(a.a+(b.a-a.a)*t)};
}
/* 竖直渐变矩形 */
static void gradRectV(float x,float y,float w,float h,Color top,Color bot){
  DrawRectangleGradientV((int)x,(int)y,(int)w,(int)h,top,bot);
}

/* ---------- 地图装饰 ---------- */
static void drawDecor(void){
  /* 深浅草地色块 */
  Color wc=A(0xffffff,0.055f);
  const float blocks[4][4]={{90,470,190,90},{700,60,230,80},{430,630,240,70},{940,360,120,150}};
  for(int i=0;i<4;i++){
    DrawEllipse((int)blocks[i][0],(int)blocks[i][1],blocks[i][2],blocks[i][3],wc);
  }
  /* 池塘 */
  for(int i=0;i<NPOND;i++){
    Pond p=PONDS[i];
    DrawEllipse((int)p.x,(int)(p.y+5),p.rx+5,p.ry+4,A(0x28301e,0.18f));
    DrawEllipse((int)p.x,(int)p.y,p.rx,p.ry,A(0x4fc3e0,1));
    DrawEllipse((int)(p.x-p.rx*0.25f),(int)(p.y-p.ry*0.3f),p.rx*0.6f,p.ry*0.6f,A(0x9fe8f5,0.8f));
    ringLine(p.x,p.y,p.rx-3,A(0xffffff,0.55f),2,0,2*PI);
    DrawEllipse((int)(p.x+p.rx*0.35f),(int)(p.y+2),8,5,A(0x66bb6a,1));
    DrawCircle((int)(p.x+p.rx*0.35f+2),(int)p.y,2.5f,A(0xf48fb1,1));
    for(int k=0;k<2;k++){
      float yy=p.y-6+k*11+sinf(G.time+k)*1.2f;
      DrawEllipse((int)(p.x-8),(int)yy,10,2.5f,A(0xffffff,0.4f));
    }
  }
  /* 石头 */
  for(int i=0;i<NROCK;i++){
    Deco d=ROCKS[i];float x=d.x,y=d.y,r=d.r;
    DrawEllipse((int)x,(int)(y+r*0.5f),r*1.1f,r*0.4f,A(0x000000,0.14f));
    DrawEllipse((int)x,(int)y,r,r*0.7f,A(0xb0b8a8,1));
    DrawEllipse((int)(x-r*0.25f),(int)(y-r*0.2f),r*0.5f,r*0.3f,A(0xe0e0e0,0.8f));
    ringLine(x,y,r*0.92f,A(0xffffff,0.45f),1.2f,0,2*PI);
  }
  /* 灌木 */
  for(int i=0;i<NBUSH;i++){
    Deco d=BUSHES[i];float x=d.x,y=d.y,r=d.r;
    DrawEllipse((int)x,(int)(y+r*0.6f),r*1.1f,r*0.35f,A(0x000000,0.12f));
    DrawCircle((int)(x-r*0.5f),(int)y,r*0.7f,A(0x3f8830,1));
    DrawCircle((int)(x+r*0.5f),(int)y,r*0.7f,A(0x4e9b35,1));
    DrawCircle((int)x,(int)(y-r*0.5f),r*0.8f,A(0x3f8830,1));
    DrawCircle((int)(x-r*0.6f),(int)(y-r*0.7f),r*0.22f,A(0xffffff,0.18f));
  }
  /* 树 */
  for(int i=0;i<NTREE;i++){
    Deco d=TREES[i];float x=d.x,y=d.y,r=d.r;
    DrawEllipse((int)x,(int)(y+r*0.85f),r*0.95f,r*0.3f,A(0x000000,0.15f));
    DrawRectangleRounded((Rectangle){x-r*0.13f,y-r*0.1f,r*0.26f,r*1.05f},0.3f,6,A(0x795548,1));
    DrawRectangleRounded((Rectangle){x-r*0.06f,y-r*0.1f,r*0.12f,r*1.05f},0.3f,6,A(0x8d6e63,1));
    unsigned int tint=(i%3==0)?0x2e7d32:((i%3==1)?0x388e3c:0x2f8f46);
    DrawCircle((int)(x-r*0.55f),(int)(y-r*0.2f),r*0.62f,A(tint,1));
    DrawCircle((int)(x+r*0.55f),(int)(y-r*0.2f),r*0.62f,A(0x43a047,1));
    DrawCircle((int)x,(int)(y-r*0.72f),r*0.72f,A(tint,1));
    DrawCircle((int)(x-r*0.6f),(int)(y-r*0.95f),r*0.26f,A(0xffffff,0.16f));
    if(i%2==0){
      DrawCircle((int)(x-r*0.3f),(int)(y-r*0.3f),2.4f,A(0xef5350,1));
      DrawCircle((int)(x+r*0.35f),(int)(y-r*0.45f),2.4f,A(0xef5350,1));
      DrawCircle((int)x,(int)(y-r*1.05f),2.4f,A(0xef5350,1));
    }
  }
  /* 路上方向箭头 */
  for(float d=140;d<gPathTotal-80;d+=250){
    Vec2 a=pathPoint(d),b=pathPoint(d+9);
    float ang=atan2f(b.y-a.y,b.x-a.x),L=9;
    Vec2 p1={a.x-cosf(ang-0.6f)*L,a.y-sinf(ang-0.6f)*L};
    Vec2 p2=a;
    Vec2 p3={a.x-cosf(ang+0.6f)*L,a.y-sinf(ang+0.6f)*L};
    DrawLineEx(p1,p2,3,A(0xffffff,0.3f));
    DrawLineEx(p2,p3,3,A(0xffffff,0.3f));
  }
}

/* ---------- 路径 ---------- */
static void drawPath(void){
  Vec2 pts[NPATH];
  for(int i=0;i<NPATH;i++)pts[i]=PATH[i];
  strokePoly(pts,NPATH,52,A(0x3c2814,0.22f));
  gradRectV(0,0,(int)W,(int)H,A(0xe2cfa6,1),A(0xd0b98a,1));
  /* 用裁剪的方式重描土路：直接分层画线段 */
  strokePoly(pts,NPATH,46,A(0xdcc59a,1));
  strokePoly(pts,NPATH,40,A(0xe6d4ac,1));
  strokePoly(pts,NPATH,38,A(0xe6d4ac,1));
  /* 石子 */
  for(int i=0;i<100;i++){
    float d=((float)i/100)*gPathTotal;Vec2 p=pathPoint(d);
    float off=(i*37)%20-10;
    DrawCircle((int)(p.x+off),(int)(p.y+((i*53)%18-9)),1.6f+((i*7)%2),A(0x967846,0.25f));
  }
}

/* ---------- 萝卜与装扮 ---------- */
static void drawEyes(float r,float y,int closed){
  float ex=r*0.34f,ey=y;
  if(closed){
    quadStroke((Vec2){-ex-r*0.2f,ey},(Vec2){-ex,ey+r*0.14f},(Vec2){-ex+r*0.2f,ey},fmaxf(1.5f,r*0.12f),A(0x2b2b2b,1));
    quadStroke((Vec2){ex-r*0.2f,ey},(Vec2){ex,ey+r*0.14f},(Vec2){ex+r*0.2f,ey},fmaxf(1.5f,r*0.12f),A(0x2b2b2b,1));
    return;
  }
  DrawEllipse((int)(-ex),(int)ey,r*0.26f,r*0.3f,A(0xffffff,1));
  DrawEllipse((int)ex,(int)ey,r*0.26f,r*0.3f,A(0xffffff,1));
  DrawCircle((int)(-ex+r*0.04f),(int)(ey+r*0.03f),r*0.13f,A(0x2b2b2b,1));
  DrawCircle((int)(ex+r*0.04f),(int)(ey+r*0.03f),r*0.13f,A(0x2b2b2b,1));
  DrawCircle((int)(-ex-r*0.05f),(int)(ey-r*0.08f),r*0.05f,A(0xffffff,0.9f));
  DrawCircle((int)(ex-r*0.05f),(int)(ey-r*0.08f),r*0.05f,A(0xffffff,0.9f));
}
static void drawMouthF(float r,unsigned int fill,unsigned int strokeC){
  DrawCircleSector((Vec2){0,r*0.42f},r*0.5f,0.15f*R2D,(PI-0.15f)*R2D,16,A(fill,1));
  ringLine(0,r*0.42f,r*0.5f,A(strokeC,1),1.6f,0.15f,PI-0.15f);
}
static void drawOutfit(int id){
  rlPushMatrix();
  if(id==1){ /* 厨师 */
    DrawCircle(-12,-46,10,A(0xffffff,1)); DrawCircle(0,-53,13,A(0xffffff,1)); DrawCircle(12,-46,10,A(0xffffff,1));
    DrawRectangleRounded((Rectangle){-18,-42,36,8},0.4f,8,A(0xeceff1,1));
    DrawRectangleRounded((Rectangle){-16,-36,32,3},0.5f,8,A(0x90a4ae,1));
  } else if(id==2){ /* 海盗 */
    Vec2 hat[4]={{-25,-40},{-19,-59},{0,-53},{19,-59}};
    Vec2 hat2[5]={{0,-53},{19,-59},{25,-40},{0,-47},{-25,-40}};
    fillPoly(hat,4,A(0x263238,1)); fillPoly(hat2,5,A(0x263238,1));
    DrawCircle(0,-48,4,A(0xffffff,1));DrawCircle(-1.5f,-49,1.4f,A(0x263238,1));DrawCircle(1.5f,-49,1.4f,A(0x263238,1));
    DrawRectangleRounded((Rectangle){-14,-14,11,9},0.3f,8,A(0x212121,1));
    DrawLineEx((Vec2){-13,-7},(Vec2){-20,-23},2,A(0x212121,1));
  } else if(id==3){ /* 公主 */
    Vec2 crown[7]={{-17,-38},{-17,-51},{-8,-44},{0,-56},{8,-44},{17,-51},{17,-38}};
    fillPoly(crown,7,A(0xffd54f,1));strokePoly(crown,7,1.5f,A(0xf9a825,1));
    DrawCircle(-11,-46,2.2f,A(0xef5350,1));DrawCircle(0,-50,2.2f,A(0xef5350,1));DrawCircle(11,-46,2.2f,A(0xef5350,1));
    DrawEllipse(21,-31,7,5,A(0xf48fb1,1));DrawEllipse(21,-21,7,5,A(0xf48fb1,1));DrawCircle(21,-26,3,A(0xec407a,1));
    DrawLineEx((Vec2){-12,-13},(Vec2){-16,-16},1.5f,A(0x5d2c0d,1));
    DrawLineEx((Vec2){12,-13},(Vec2){16,-16},1.5f,A(0x5d2c0d,1));
  } else if(id==4){ /* 忍者 */
    Vec2 mask[6]={{-20,-4},{0,4},{20,-4},{17,14},{0,16},{-17,14}};
    fillPoly(mask,6,A(0x37474f,1));
    DrawRectangleRounded((Rectangle){-24,-22,48,10},0.3f,8,A(0x263238,1));
    DrawCircle(0,-17,2.6f,A(0xef5350,1));
    quadStroke((Vec2){20,-18},(Vec2){31,-16},(Vec2){34,-8},6,A(0x263238,1));
    quadStroke((Vec2){21,-14},(Vec2){30,-8},(Vec2){31,1},6,A(0x263238,1));
  } else if(id==5){ /* 宇航员 */
    BeginBlendMode(BLEND_ADDITIVE);DrawEllipse(0,-10,26,29,A(0xb3e5fc,0.28f));EndBlendMode();
    ringLine(0,-10,26,A(0xcfd8dc,1),4,0,2*PI);
    ringLine(-8,-21,10,A(0xffffff,0.8f),3,PI*1.15f,PI*1.7f);
    DrawRectangleRounded((Rectangle){-3,-44,6,10},0.3f,8,A(0x90a4ae,1));
    DrawCircle(0,-45,4,A(0xef5350,1));
    DrawRectangleRounded((Rectangle){-16,-39,32,6},0.5f,8,A(0x607d8b,1));
  } else if(id==6){ /* 圣诞 */
    Vec2 hat[5]={{-22,-38},{-14,-64},{10,-59},{17,-40},{-22,-38}};
    fillPoly(hat,5,A(0xd32f2f,1));
    DrawEllipse(0,-39,24,6,A(0xffffff,1));DrawCircle(13,-58,6,A(0xffffff,1));
    DrawEllipse(0,14,15,9,A(0xffffff,1));DrawCircle(0,7,4,A(0xffffff,1));
  } else if(id==7){ /* 青蛙 */
    DrawCircleSector((Vec2){0,-24},26,PI*R2D,0,20,A(0x558b2f,1));
    int fx_[2]={-12,12};
    for(int i=0;i<2;i++){
      DrawCircle(fx_[i],-46,10,A(0x8bc34a,1));DrawCircle(fx_[i],-46,6,A(0xffffff,1));DrawCircle(fx_[i],-45,3,A(0x263238,1));
    }
    Vec2 t1[3]={{-9,12},{0,7},{0,17}},t2[3]={{9,12},{0,7},{0,17}};
    fillPoly(t1,3,A(0xef5350,1));fillPoly(t2,3,A(0xef5350,1));DrawCircle(0,12,2.5f,A(0xc62828,1));
  }
  rlPopMatrix();
}
static void drawCarrot(float x,float y){
  float breathe=sinf(G.time*2)*2;
  rlPushMatrix();
  rlTranslatef(x,y+breathe,0);
  DrawEllipse(0,42,26,8,A(0x000000,0.18f));
  /* 叶子 */
  float sway=sinf(G.time*1.6f)*4;
  quadStroke((Vec2){-11,-26},(Vec2){-20,-38},(Vec2){-20,-50},8,A(0x2e7d32,1));
  quadStroke((Vec2){0,-28},(Vec2){sway*0.6f,-42},(Vec2){sway*0.6f,-58},8,A(0x2e7d32,1));
  quadStroke((Vec2){11,-26},(Vec2){20,-38},(Vec2){20,-48},8,A(0x2e7d32,1));
  quadStroke((Vec2){-6,-26},(Vec2){-10,-40},(Vec2){-10,-46},4,A(0x43a047,1));
  quadStroke((Vec2){7,-26},(Vec2){11,-38},(Vec2){11,-44},4,A(0x43a047,1));
  /* 身体（用多边形近似萝卜形状 + 分层渐变） */
  Vec2 body[14];
  body[0]=(Vec2){-23,-24};body[1]=(Vec2){-26,-6};body[2]=(Vec2){-22,14};body[3]=(Vec2){-12,32};
  body[4]=(Vec2){0,42};body[5]=(Vec2){12,32};body[6]=(Vec2){22,14};body[7]=(Vec2){26,-6};body[8]=(Vec2){23,-24};
  body[9]=(Vec2){12,-31};body[10]=(Vec2){0,-36};body[11]=(Vec2){-12,-31};
  const OutfitDef *o=&OUTFITS[outfitId];
  fillPoly(body,12,A(o->c[0],1));
  /* 渐变层：从下到上叠色 */
  Vec2 band[10];
  band[0]=(Vec2){-24,6};band[1]=(Vec2){-19,26};band[2]=(Vec2){0,42};band[3]=(Vec2){19,26};band[4]=(Vec2){24,6};
  band[5]=(Vec2){20,8};band[6]=(Vec2){15,24};band[7]=(Vec2){0,36};band[8]=(Vec2){-15,24};band[9]=(Vec2){-20,8};
  fillPoly(band,10,A(o->c[3],0.55f));
  DrawEllipse(-10,-8,5,13,A(0xffffff,0.35f));
  rlRotatef(0,0,0,1);
  /* 横纹 */
  for(int i=0;i<4;i++){
    float yy=-12+i*10;
    quadStroke((Vec2){-18+i,yy},(Vec2){0,yy+4},(Vec2){18-i,yy},2,A(0xb4500a,0.35f));
  }
  /* 表情 */
  DrawEllipse(-8,-9,3.4f,4.2f,A(0x5d2c0d,1));DrawEllipse(8,-9,3.4f,4.2f,A(0x5d2c0d,1));
  DrawCircle(-9,-10.5f,1.2f,A(0xffffff,1));DrawCircle(7,-10.5f,1.2f,A(0xffffff,1));
  ringLine(0,1,6,A(0x5d2c0d,1),2.4f,0.15f,PI-0.15f);
  DrawCircle(-15,1,5,A(0xff7878,0.45f));DrawCircle(15,1,5,A(0xff7878,0.45f));
  drawOutfit(outfitId);
  if(G.carrotFlash>0){
    gAlpha=G.carrotFlash*0.9f;fillPoly(body,12,A(0xff1744,1));gAlpha=1;
  }
  /* 血条 */
  float w=70,hp=G.carrotHp/10.0f;
  DrawRectangle((int)(-w/2-2),-74,(int)(w+4),11,A(0x000000,0.45f));
  unsigned int hc=hp>0.5f?0x66bb6a:(hp>0.25f?0xffa726:0xef5350);
  DrawRectangle((int)(-w/2),-72,(int)(w*hp),7,A(hc,1));
  DrawRectangleLines((int)(-w/2-2),-74,(int)(w+4),11,A(0xffffff,0.5f));
  rlPopMatrix();
}

/* ---------- 可清除障碍 ---------- */
static void drawObstacles(void){
  for(int i=0;i<G.obsN;i++){
    Obstacle *o=&G.obs[i]; if(!o->alive)continue;
    float x=o->x,y=o->y,sway=sinf(G.time*1.7f+o->phase)*1.2f;
    rlPushMatrix();rlTranslatef(x,y,0);
    DrawEllipse(0,15,25,8,A(0x000000,0.18f));
    if(o->type==0){ /* rock */
      Vec2 p[6]={{-18,12},{-20,-2},{-9,-17},{8,-19},{19,-6},{17,12}};
      fillPoly(p,6,A(0x9ea39e,1));strokePoly(p,6,1.5f,A(0xffffff,0.5f));
      DrawLineEx((Vec2){-6,-16},(Vec2){-2,-3},1.4f,A(0x3c3c3c,0.35f));
      DrawLineEx((Vec2){-2,-3},(Vec2){-9,7},1.4f,A(0x3c3c3c,0.35f));
      DrawLineEx((Vec2){8,-16},(Vec2){3,-4},1.4f,A(0x3c3c3c,0.35f));
      DrawLineEx((Vec2){3,-4},(Vec2){11,6},1.4f,A(0x3c3c3c,0.35f));
      Vec2 hi[3]={{-18,12},{-20,-2},{-9,-17}};
      fillPoly(hi,3,A(0xe0e0e0,0.55f));
    } else if(o->type==1){ /* tree */
      DrawRectangleRounded((Rectangle){-7,-4,14,20},0.25f,8,A(0x6d4c41,1));
      DrawRectangleRounded((Rectangle){-2,-4,5,20},0.25f,8,A(0x8d6e63,1));
      DrawCircle(-13+sway*0.3f,-12,13,A(0x2e7d32,1));
      DrawCircle(13+sway*0.3f,-12,13,A(0x43a047,1));
      DrawCircle(0,-24,15,A(0x2e7d32,1));
      DrawCircle(-15,-25,4,A(0xffffff,0.16f));
      DrawCircle(-8,-14,2.3f,A(0xef5350,1));DrawCircle(9,-19,2.3f,A(0xef5350,1));DrawCircle(0,-31,2.3f,A(0xef5350,1));
    } else if(o->type==2){ /* thorn */
      DrawCircle(-12,4,12,A(0x2e7d32,1));DrawCircle(12,4,12,A(0x388e3c,1));DrawCircle(0,-8,14,A(0x2e7d32,1));
      for(int k=0;k<7;k++){
        float a=k*2*PI/7+0.3f;
        DrawLineEx((Vec2){cosf(a)*10,sinf(a)*8},(Vec2){cosf(a)*20,sinf(a)*16},2,A(0x1b5e20,1));
      }
      DrawCircle(-9,-10,2.4f,A(0xef5350,1));DrawCircle(10,-6,2.4f,A(0xef5350,1));DrawCircle(2,-19,2.4f,A(0xef5350,1));
    } else { /* crystal */
      DrawEllipse(0,12,19,6,A(0x5e35b1,0.25f));
      float dx[3]={-11,2,12},dy[3]={4,6,6},rr[3]={9,11,8},top[3]={-10,-20,-8};
      for(int k=0;k<3;k++){
        Vec2 p[3]={{dx[k],top[k]+sway*0.4f},{dx[k]+rr[k],dy[k]},{dx[k]-rr[k],dy[k]}};
        fillPoly(p,3,A(0x9c6ade,1));strokePoly(p,3,1.2f,A(0xffffff,0.55f));
        Vec2 hi[3]={{dx[k],top[k]},{dx[k]+rr[k]*0.4f,dy[k]},{dx[k],dy[k]}};
        fillPoly(hi,3,A(0xe1bee7,0.7f));
      }
    }
    if(o->hitFlash>0){
      BeginBlendMode(BLEND_ADDITIVE);
      DrawCircle(0,-4,23,A(0xffffff,0.75f*o->hitFlash));
      EndBlendMode();
    }
    rlPopMatrix();
    float ratio=fmaxf(0,o->hp/o->maxHp);
    if(ratio<1){
      float w=42,h=5,bx=x-w/2,by=y-37;
      DrawRectangleRounded((Rectangle){bx-1,by-1,w+2,h+2},0.4f,8,A(0x000000,0.55f));
      unsigned int hc=ratio>0.5f?0x66bb6a:(ratio>0.25f?0xffd54f:0xef5350);
      DrawRectangleRounded((Rectangle){bx,by,w*ratio,h},0.4f,8,A(hc,1));
    }
    textC(OBSDEF[o->type].name,x,y-45,10,A(0xffffff,0.85f));
  }
}

/* ---------- 炮塔 ---------- */
static void drawTower(Tower *t){
  float stR=towerStatsRange(t->type,t->lv);
  if((menuOpen&&menu.slot==t->slot)||sel==t->slot){
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient((int)t->x,(int)t->y,stR,A(0xffffff,0.10f),A(0xffffff,0.02f));
    EndBlendMode();
    dashedCircle(t->x,t->y,stR,A(0xffffff,0.65f),8,6,2);
  }
  rlPushMatrix();rlTranslatef(t->x,t->y,0);
  float grow=towerGrow(t->lv)*(1+sinf(t->pop*PI)*0.16f)*(1+sinf(G.time*2+t->phase)*0.015f);
  rlScalef(grow,grow,1);
  rlTranslatef(0,sinf(G.time*1.9f+t->phase)*1.3f,0);
  DrawEllipse(0,13,21,7.5f,A(0x000000,0.22f));
  DrawEllipse(0,11,19,7,A(0x8a7b6b,1));
  DrawEllipse(0,7,18,7,A(0x9c8b76,1));
  ringLine(0,6,13,A(0xffffff,0.25f),1,0,2*PI);

  unsigned int lvCol=(t->lv==1)?0xc8e6c9:((t->lv==2)?0x81c784:((t->lv==3)?0xffd54f:0xffca28));
  float rec=t->recoil*4,ang=t->aim;
  rlPushMatrix();rlTranslatef(0,-4,0);rlRotatef((ang+PI/2)*R2D,0,0,1);rlTranslatef(0,rec*0.8f,0);

  int tp=t->type;
  if(tp==T_BOTTLE){
    DrawRectangleRounded((Rectangle){-11,-30,22,32},0.4f,10,A(0x4fc3f7,1));
    DrawRectangleRounded((Rectangle){-8,-14,16,15},0.4f,10,A(0x1e82c8,0.85f));
    DrawRectangleRounded((Rectangle){-7,-26,3.5f,16},0.5f,10,A(0xffffff,0.65f));
    for(int k=0;k<3;k++){
      float by=2-fmodf(G.time*11+k*7,16);
      DrawCircle(-3+k*3.5f,by,1.1f+k*0.2f,A(0xe1f5fe,0.75f));
    }
    DrawRectangleRounded((Rectangle){-6,-40,12,12},0.35f,10,A(0x3ba9dd,1));
    DrawRectangleRounded((Rectangle){-4.5f,-38,2.5f,8},0.5f,10,A(0xffffff,0.4f));
    DrawRectangleRounded((Rectangle){-6.5f,-48,13,9},0.35f,10,A(0xb07d46,1));
    DrawRectangle((int)-6.5f,-44,13,1,A(0x000000,0.15f));
    if(t->fireFlash>0){ float a=t->fireFlash/0.13f;gAlpha=a;DrawEllipse(0,-50,7,10,A(0xbdefff,1));gAlpha=1; }
    DrawLineEx((Vec2){-11,-20},(Vec2){11,-20},2,A(0xcfd8dc,1));
  } else if(tp==T_FAN){
    DrawRectangleRounded((Rectangle){-4,-18,8,14},0.3f,8,A(0x6d4c41,1));
    DrawRectangleRounded((Rectangle){-5,-20,10,5},0.4f,8,A(0x8d6e63,1));
    rlPushMatrix();rlTranslatef(0,-26,0);
    for(int i=0;i<3;i++){
      rlPushMatrix();rlRotatef(t->spin*R2D+i*120,0,0,1);
      Vec2 blade[4]={{0,0},{11,-6},{7,-17},{2,-15}};
      fillPoly(blade,4,A(0xf57c00,1));
      Vec2 hi[3]={{0,0},{8,-5},{5,-14}};
      fillPoly(hi,3,A(0xffe0b2,0.7f));
      rlPopMatrix();
    }
    DrawCircleGradient(0,0,7,A(0xfff8e1,1),A(0xef6c00,1));
    DrawCircle(0,0,6.5f,A(0xef6c00,0.1f));
    ringLine(0,0,6.5f,A(0xbf360c,1),1.5f,0,2*PI);
    ringLine(0,0,19,A(0x787878,0.55f),1.2f,0,2*PI);
    for(int a=0;a<4;a++) DrawLineEx((Vec2){cosf(a*PI/2)*6,sinf(a*PI/2)*6},(Vec2){cosf(a*PI/2)*19,sinf(a*PI/2)*19},1.2f,A(0x787878,0.55f));
    rlPopMatrix();
  } else if(tp==T_STAR){
    DrawRectangleRounded((Rectangle){-5,-16,10,14},0.35f,8,A(0x7e57c2,1));
    DrawRectangleRounded((Rectangle){-3.5f,-19,7,5},0.4f,8,A(0xb39ddb,1));
    float flt_=sinf(G.time*2.4f)*2;
    rlPushMatrix();rlTranslatef(0,-28+flt_,0);rlRotatef(G.time*0.8f*R2D,0,0,1);
    glow(0,0,20,0xffeb3c,0.7f);
    DrawPoly((Vec2){0,0},5,17,0,A(0xffee58,1));
    DrawPoly((Vec2){0,0},5,17,0,A(0xfffde7,0.25f));
    rlPopMatrix();
    for(int k=0;k<3;k++){
      float a=G.time*2+k*2.1f;
      DrawCircle(cosf(a)*14,-28+flt_+sinf(a)*7,1.8f,A(0xfffde7,0.9f));
    }
    if(t->fireFlash>0){gAlpha=t->fireFlash/0.13f;DrawCircle(0,-34,14,A(0xfff59d,0.9f));gAlpha=1;}
  } else if(tp==T_SUN){
    DrawRectangleRounded((Rectangle){-7,-14,14,12},0.3f,8,A(0x8d6e63,1));
    float pulse=1+sinf(G.time*3)*0.04f+(t->fireFlash>0?0.15f:0);
    rlPushMatrix();rlTranslatef(0,-26,0);rlScalef(pulse,pulse,1);
    glow(0,0,34,0xffa726,0.9f);
    for(int i=0;i<12;i++){
      float a=i*PI/6+G.time*1.2f,len=12+sinf(G.time*6+i)*3;
      Vec2 p[3]={{cosf(a)*11,sinf(a)*11},{cosf(a+0.16f)*(11+len),sinf(a+0.16f)*(11+len)},{cosf(a+0.32f)*11,sinf(a+0.32f)*11}};
      fillPoly(p,3,A(i%2?0xffb300:0xff7043,1));
    }
    DrawCircleGradient(0,0,13,A(0xfffde7,1),A(0xff9800,1));
    rlPopMatrix();
  } else if(tp==T_ICE){
    DrawRectangleRounded((Rectangle){-8,-15,16,13},0.35f,8,A(0x546e7a,1));
    rlPushMatrix();rlTranslatef(0,-27,0);
    glow(0,0,26,0x81d4fa,0.7f);
    rlPushMatrix();rlRotatef(G.time*0.5f*R2D,0,0,1);
    for(int i=0;i<6;i++){
      rlPushMatrix();rlRotatef(i*60,0,0,1);
      Vec2 p[4]={{0,-4},{4,-10},{0,-21},{-4,-10}};
      fillPoly(p,4,A(0x81d4fa,1));
      Vec2 hi[3]={{0,-4},{0,-21},{-4,-10}};
      fillPoly(hi,3,A(0xe1f5fe,0.8f));
      rlPopMatrix();
    }
    rlPopMatrix();
    DrawCircle(0,0,5.5f,A(0xe1f5fe,1));
    if(t->fireFlash>0){gAlpha=t->fireFlash/0.13f;ringLine(0,0,14,A(0xffffff,1),2,0,2*PI);gAlpha=1;}
    rlPopMatrix();
  } else if(tp==T_LIGHTNING){
    DrawRectangleRounded((Rectangle){-8,-16,16,14},0.35f,8,A(0x5e35b1,1));
    rlPushMatrix();rlTranslatef(0,-26,0);
    glow(0,0,22,0xce93d8,0.7f);
    for(int i=0;i<3;i++) ringLine(0,6-i*5,7-i*0.8f,A(0x7e57c2,1),3,0,2*PI);
    for(int k=0;k<4;k++){
      float a=G.time*5+k*PI/2;
      DrawLineEx((Vec2){0,0},(Vec2){cosf(a)*9+(frnd()-0.5f)*3,sinf(a)*9},1.4f,A(0xf3e5f5,1));
      DrawLineEx((Vec2){cosf(a)*9,sinf(a)*9},(Vec2){cosf(a+0.4f)*15,sinf(a+0.4f)*15+(frnd()-0.5f)*3},1.4f,A(0xf3e5f5,1));
    }
    DrawCircle(0,0,5,A(0xffffff,1));
    rlPopMatrix();
  } else if(tp==T_POISON){
    DrawRectangleRounded((Rectangle){-8,-15,16,13},0.35f,8,A(0x33691e,1));
    rlPushMatrix();rlTranslatef(0,-27,0);
    DrawEllipse(0,-4,12,9,A(0x7cb342,1));
    DrawEllipse(0,-4,12,9,A(0x558b2f,0.4f));
    DrawEllipse(-3,-7,5,3,A(0xdcedc8,0.9f));
    for(int k=0;k<3;k++){
      float a=G.time*1.6f+k*2.1f;
      DrawCircle(cosf(a)*7,-4+sinf(a)*4,1.8f,A(0xdcedc8,0.85f));
    }
    Vec2 p[3]={{-3,3},{0,10},{3,3}};
    fillPoly(p,3,A(0x33691e,1));
    rlPopMatrix();
  }
  rlPopMatrix(); /* 旋转组结束 */

  /* 等级宝石 */
  float startX=-(t->lv-1)*4.2f;
  for(int i=0;i<t->lv;i++){
    glow(startX+i*8.4f,10.5f,6,lvCol,0.5f);
    DrawCircle(startX+i*8.4f,10.5f,2.8f,A(lvCol,1));
    ringLine(startX+i*8.4f,10.5f,2.8f,A(0x000000,0.4f),1,0,2*PI);
  }
  /* 装填进度环 */
  if(t->target&&t->cool>0&&stRate>0.3f){
    float p=1-fmaxf(0,t->cool)/stRate;
    ringLine(0,8,20,A(0xffffff,0.32f),2,-PI/2,-PI/2+2*PI*p);
  }
  if(t->alert>0){
    gAlpha=fminf(1,t->alert*1.5f);
    textC("!",0,-48-t->alert*4,15,A(0xffffff,1));
    gAlpha=1;
  }
  if(t->lv>=3) ringLine(0,11,21,A(t->lv>=4?0xffd54f:0xffffff,t->lv>=4?0.85f:0.5f),1.6f,0,2*PI);
  /* 血条 */
  float hpR=fmaxf(0,t->hp/t->maxHp);
  if(hpR<0.999f){
    float bw=42,by=-58-4*(t->lv-1);
    DrawRectangleRounded((Rectangle){-bw/2-1,by-1,bw+2,7},0.4f,8,A(0x000000,0.55f));
    unsigned int hc=hpR>0.5f?0x66bb6a:(hpR>0.25f?0xffa726:0xef5350);
    DrawRectangleRounded((Rectangle){-bw/2,by,bw*hpR,5},0.4f,8,A(hc,1));
  }
  if(t->hitFlash>0){gAlpha=t->hitFlash*0.5f;DrawCircle(0,-16,20,A(0xff5252,1));gAlpha=1;}
  rlPopMatrix();
}

/* ---------- 怪物 ---------- */
static void drawEnemy(Enemy *e){
  Vec2 p=enemyPos(e);const EnemyDef *d=&ENEMY[e->type];
  float r=d->r*e->scale,bob=sinf(e->wob)*2;
  rlPushMatrix();
  float sy=d->fly?26:r*0.85f;
  DrawEllipse((int)p.x,(int)(p.y+sy),r*0.85f,r*0.32f,A(0x000000,0.16f));
  rlTranslatef(p.x,p.y+bob,0);
  if(e->hitFlash>0)rlTranslatef((frnd()-0.5f)*3,0,0);
  if(e->atkAnim>0&&e->atkSlot>=0&&e->atkSlot<NSLOTS&&G.towers[e->atkSlot]){
    Tower*tw=G.towers[e->atkSlot];
    float a=atan2f((tw->y-9)-p.y,tw->x-p.x),lung=sinf((1-e->atkAnim)*PI)*6;
    rlTranslatef(cosf(a)*lung,sinf(a)*lung,0);
    rlRotatef(sinf((1-e->atkAnim)*PI)*a*0.12f*R2D,0,0,1);
  }
  rlRotatef(sinf(e->dist/22+e->phase)*0.045f*R2D,0,0,1);
  if(!d->fly){
    float step=sinf(e->dist/11+e->phase)*2.8f;
    DrawEllipse((int)(-r*0.45f),(int)(r*0.72f+step),r*0.2f,r*0.28f,A(e->dark,1));
    DrawEllipse((int)(r*0.45f),(int)(r*0.72f-step),r*0.2f,r*0.28f,A(e->dark,1));
    if(e->type==E_TANK||e->type==E_BOSS||e->type==E_OGRE||e->type==E_DINO||e->type==E_BEETLE){
      DrawEllipse((int)(-r*0.75f),(int)(r*0.6f-step),r*0.16f,r*0.24f,A(e->dark,1));
      DrawEllipse((int)(r*0.75f),(int)(r*0.6f+step),r*0.16f,r*0.24f,A(e->dark,1));
    }
  }
  unsigned int col=e->color,dark=e->dark;
  rlPushMatrix();
  if(e->hurt>0)rlScalef(1+e->hurt*0.12f,1-e->hurt*0.12f,1);

  int tp=e->type;
  if(tp==E_NORMAL){
    float sq=1+sinf(e->wob*2)*0.06f;
    rlPushMatrix();rlScalef(1/sq,sq,1);
    DrawCircleGradient(0,0,r,A(0xc7aef0,1),A(col,1));
    DrawCircle(0,0,r,A(dark,0.35f));
    quadStroke((Vec2){-r*0.4f,-r*0.9f},(Vec2){-r*0.4f,-r*1.3f},(Vec2){-r*0.55f,-r*1.35f},2,A(dark,1));
    quadStroke((Vec2){r*0.4f,-r*0.9f},(Vec2){r*0.4f,-r*1.3f},(Vec2){r*0.55f,-r*1.35f},2,A(dark,1));
    DrawCircle(-r*0.55f,-r*1.35f,2.2f,A(0xffe082,1));DrawCircle(r*0.55f,-r*1.35f,2.2f,A(0xffe082,1));
    rlPopMatrix();
    drawEyes(r,-r*0.15f,e->blinkT>0);drawMouthF(r*0.3f,0xffffff,0x5d4037);
  } else if(tp==E_FAST){
    for(int k=0;k<3;k++){
      float a=PI+sinf(e->wob*3+k)*0.25f,len=r*1.6f-k*3;
      Vec2 p_[3]={{0,0},{cosf(a-0.35f)*len,sinf(a-0.35f)*len},{cosf(a+0.35f)*len,sinf(a+0.35f)*len}};
      fillPoly(p_,3,A(k==0?0xffab91:0xff5722,k==0?0.55f:0.35f));
    }
    DrawEllipse(0,0,r,r*0.9f,A(col,1));
    DrawEllipse(-r*0.2f,-r*0.2f,r*0.5f,r*0.4f,A(0xffab91,0.8f));
    DrawLineEx((Vec2){-r*0.62f,-r*0.42f},(Vec2){-r*0.2f,-r*0.2f},2.2f,A(0x4a0f0a,1));
    DrawLineEx((Vec2){r*0.62f,-r*0.42f},(Vec2){r*0.2f,-r*0.2f},2.2f,A(0x4a0f0a,1));
    drawEyes(r,-r*0.05f,e->blinkT>0);drawMouthF(r*0.35f,0xffffff,0x4a0f0a);
  } else if(tp==E_TANK){
    DrawRectangleRounded((Rectangle){-r,-r*0.9f,r*2,r*1.8f},0.25f,10,A(col,1));
    DrawRectangleRounded((Rectangle){-r,-r*0.9f,r*0.5f,r*1.8f},0.25f,10,A(0xb0a094,0.5f));
    DrawRectangleRounded((Rectangle){-r,-r*0.9f,r*2,r*1.8f},0.25f,10,A(0x000000,0.0f));
    const float rv[4][2]={{-0.7f,-0.6f},{0.7f,-0.6f},{-0.7f,0.6f},{0.7f,0.6f}};
    for(int i=0;i<4;i++)DrawCircle(r*rv[i][0],r*rv[i][1],1.8f,A(0xffffff,0.5f));
    DrawCircleSector((Vec2){0,-r*0.55f},r*0.75f,PI*R2D,0,16,A(0xeceff1,1));
    DrawRectangle((int)(-r*0.85f),(int)(-r*0.62f),(int)(r*1.7f),3,A(0x90a4ae,1));
    DrawCircle(0,-r*1.3f,3,A(0xcfd8dc,1));
    drawEyes(r*0.9f,r*0.1f,e->blinkT>0);
    DrawLineEx((Vec2){-r*0.35f,r*0.5f},(Vec2){r*0.35f,r*0.5f},2,A(0x37474f,1));
  } else if(tp==E_FLY){
    float flap=sinf(e->wob*4)*0.7f;
    rlPushMatrix();rlTranslatef(-r*0.6f,-r*0.3f,0);rlRotatef((-0.6f-flap)*R2D,0,0,1);
    DrawEllipse(0,0,r*0.9f,r*0.4f,A(0xe0f7fa,0.75f));ringLine(0,0,r*0.9f,A(0x009688,0.6f),1.2f,0,2*PI);rlPopMatrix();
    rlPushMatrix();rlTranslatef(r*0.6f,-r*0.3f,0);rlRotatef((0.6f+flap)*R2D,0,0,1);
    DrawEllipse(0,0,r*0.9f,r*0.4f,A(0xe0f7fa,0.75f));ringLine(0,0,r*0.9f,A(0x009688,0.6f),1.2f,0,2*PI);rlPopMatrix();
    DrawEllipse(0,0,r*0.85f,r,A(col,1));
    DrawEllipse(-r*0.2f,-r*0.3f,r*0.4f,r*0.4f,A(0xb2ebf2,0.9f));
    Vec2 st[3]={{0,r*0.9f},{-3,r*1.4f},{3,r*1.4f}};fillPoly(st,3,A(dark,1));
    drawEyes(r*0.85f,-r*0.15f,e->blinkT>0);drawMouthF(r*0.28f,0xffffff,0x004d40);
  } else if(tp==E_BAT){
    float flap=sinf(e->wob*7)*0.55f;
    for(int s=-1;s<=1;s+=2){
      rlPushMatrix();rlScalef(s,1,1);rlRotatef((-0.3f-flap)*R2D,0,0,1);
      Vec2 w[5]={{0,-r*0.2f},{r*1.1f,-r*1.15f},{r*1.85f,-r*0.6f},{r*1.6f,-r*0.1f},{r*0.9f,r*0.15f}};
      fillPoly(w,5,A(dark,1));strokePoly(w,5,1.4f,A(col,1));
      rlPopMatrix();
    }
    Vec2 ear1[3]={{-r*0.55f,-r*0.5f},{-r*0.75f,-r*1.3f},{-r*0.15f,-r*0.75f}};
    Vec2 ear2[3]={{r*0.55f,-r*0.5f},{r*0.75f,-r*1.3f},{r*0.15f,-r*0.75f}};
    fillPoly(ear1,3,A(dark,1));fillPoly(ear2,3,A(dark,1));
    DrawEllipse(0,0,r*0.8f,r,A(col,1));
    drawEyes(r*0.8f,-r*0.12f,e->blinkT>0);
    Vec2 f1[3]={{-r*0.2f,r*0.32f},{-r*0.08f,r*0.32f},{-r*0.14f,r*0.55f}};
    Vec2 f2[3]={{r*0.2f,r*0.32f},{r*0.08f,r*0.32f},{r*0.14f,r*0.55f}};
    fillPoly(f1,3,A(0xffffff,1));fillPoly(f2,3,A(0xffffff,1));
  } else if(tp==E_SHIELD){
    DrawCircle(0,0,r,A(col,1));DrawCircle(-r*0.2f,-r*0.2f,r*0.6f,A(0xcfd8dc,0.5f));
    drawEyes(r,-r*0.15f,e->blinkT>0);
    DrawLineEx((Vec2){-r*0.3f,r*0.45f},(Vec2){r*0.3f,r*0.45f},2,A(0x263238,1));
    if(e->shield>0){
      float sa=0.35f+0.45f*(e->shield/e->shieldMax);
      DrawCircleSector((Vec2){0,0},r+7,-0.95f*R2D,0.95f*R2D,16,A(0x81d4fa,sa*0.5f));
      ringLine(0,0,r+7,A(0x4fc3f7,sa+0.2f),2.5f,-0.95f,0.95f);
      ringLine(0,0,r+7,A(0xffffff,0.8f),1.5f,-0.6f,-0.1f);
    }
  } else if(tp==E_SPLIT){
    float wob=sinf(e->wob*2.2f)*0.1f;
    gAlpha=0.88f;
    DrawCircleGradient(0,0,r*1.2f,A(0xf1f8e9,1),A(col,1));
    DrawCircle(0,0,r,A(dark,0.25f));
    DrawCircle(-r*0.4f,-r*0.3f,r*0.16f,A(0xffffff,0.45f));
    DrawCircle(r*0.35f,-r*0.1f,r*0.12f,A(0xffffff,0.45f));
    DrawEllipse(-r*0.45f,-r*0.55f,r*0.18f,r*0.1f,A(0xffffff,0.6f));
    gAlpha=1;
    drawEyes(r*0.9f,-r*0.2f,e->blinkT>0);drawMouthF(r*0.3f,0x33691e,0x33691e);
    (void)wob;
  } else if(tp==E_MUSH){
    DrawRectangleRounded((Rectangle){-r*0.5f,-r*0.1f,r,r*1.05f},0.35f,10,A(0xf5f0dc,1));
    float wob=sinf(e->wob*1.8f)*0.05f;
    rlPushMatrix();rlScalef(1+wob,1-wob,1);
    DrawCircleSector((Vec2){0,-r*0.25f},r*1.15f,PI*R2D,0,20,A(col,1));
    const float sp[4][2]={{-0.6f,-0.75f},{0.35f,-0.95f},{0.65f,-0.5f},{-0.1f,-1.25f}};
    for(int i=0;i<4;i++)DrawCircle(r*sp[i][0],r*sp[i][1],r*(i==0?0.2f:0.14f),A(0xffffff,0.85f));
    rlPopMatrix();
    drawEyes(r*0.65f,r*0.38f,e->blinkT>0);drawMouthF(r*0.22f,0xffffff,0x8d6e63);
  } else if(tp==E_OGRE){
    DrawRectangleRounded((Rectangle){-r*0.92f,-r*0.05f,r*0.4f,r},0.2f,8,A(dark,1));
    rlPushMatrix();rlTranslatef(r,-r*0.15f,0);rlRotatef(sinf(e->wob*3)*0.25f*R2D,0,0,1);
    DrawRectangleRounded((Rectangle){-3,-r,6,r*1.35f},0.3f,8,A(0x5d4037,1));
    DrawEllipse(0,-r*1.05f,r*0.42f,r*0.5f,A(0x8d6e63,1));
    for(int k=0;k<5;k++){float a=k*2*PI/5;DrawCircle(cosf(a)*r*0.4f,-r*1.05f+sinf(a)*r*0.48f,2.4f,A(0xffffff,1));}
    rlPopMatrix();
    DrawCircleGradient(0,0,r*1.15f,A(0xd7ccc8,1),A(col,1));
    DrawEllipse(r*0.12f,-r*0.15f,r*0.42f,r*0.46f,A(0xffffff,1));
    DrawCircle(r*0.17f,-r*0.12f,r*0.2f,A(e->blinkT>0?0x3e2723:0xb71c1c,1));
    DrawLineEx((Vec2){-r*0.42f,-r*0.78f},(Vec2){r*0.5f,-r*0.64f},4,A(dark,1));
    DrawEllipse(0,r*0.52f,r*0.5f,r*0.28f,A(0x3e2723,1));
    Vec2 tooth[3]={{-r*0.34f,r*0.36f},{-r*0.18f,r*0.68f},{-r*0.02f,r*0.36f}};
    fillPoly(tooth,3,A(0xffffff,1));
  } else if(tp==E_GHOST){
    float flt_=sinf(e->wob*2.5f)*3;
    rlPushMatrix();rlTranslatef(0,flt_,0);gAlpha=0.82f;
    Vec2 gh[10];int gn=0;
    gh[gn++]=(Vec2){-r,-r*0.1f};
    Vec2 q0={-r,-r*0.1f},q1={0,-r*1.6f},q2={r,-r*0.1f};
    quadPts(q0,q1,q2,&gh[gn],6);gn+=6;
    for(int k=0;k<4;k++){
      float x0=r-k*(r/2),x1=x0-r/2;
      gh[gn++]=(Vec2){x0,r*0.75f};
      gh[gn++]=(Vec2){(x0+x1)/2,r*0.5f+sinf(e->wob*3+k)*4};
    }
    gh[gn++]=(Vec2){-r,r*0.75f};
    fillPoly(gh,gn,A(col,1));
    gAlpha=1;rlPopMatrix();
    DrawEllipse(-r*0.38f,-r*0.2f,r*0.2f,r*0.3f,A(0x311b92,1));
    DrawEllipse(r*0.38f,-r*0.2f,r*0.2f,r*0.3f,A(0x311b92,1));
    DrawCircle(-r*0.32f,-r*0.28f,2,A(0xffffff,1));DrawCircle(r*0.44f,-r*0.28f,2,A(0xffffff,1));
    DrawEllipse(0,r*0.35f,r*0.16f,r*0.24f,A(0x4a148c,1));
  } else if(tp==E_BEETLE){
    DrawEllipse(0,0,r,r*0.9f,A(col,1));
    DrawLineEx((Vec2){0,-r*0.85f},(Vec2){0,r*0.85f},1.8f,A(0x000000,0.4f));
    for(int k=1;k<3;k++){
      float yy=-r*0.5f+k*r*0.5f;
      quadStroke((Vec2){-r*0.85f,yy},(Vec2){0,yy+5},(Vec2){r*0.85f,yy},1.8f,A(0x000000,0.4f));
    }
    rlPushMatrix();
    quadStroke((Vec2){-r*0.15f,-r*0.8f},(Vec2){-r*0.8f,-r*1.9f},(Vec2){-r*1.3f,-r*1.5f},4,A(0x90a4ae,1));
    rlPopMatrix();
    for(int s=-1;s<=1;s+=2)for(int k=0;k<3;k++){
      float yy=-r*0.4f+k*r*0.5f,sw=sinf(e->wob*4+k)*2;
      DrawLineEx((Vec2){s*r*0.7f,yy},(Vec2){s*r*1.35f,yy+6+sw},2.4f,A(dark,1));
    }
    drawEyes(r*0.75f,-r*0.1f,e->blinkT>0);
  } else if(tp==E_DINO){
    quadStroke((Vec2){-r*0.6f,r*0.35f},(Vec2){-r*1.7f,r*0.1f+sinf(e->wob*2)*5},(Vec2){-r*2.1f,-r*0.4f},8,A(dark,1));
    for(int k=0;k<5;k++){
      float xx=-r*0.8f+k*r*0.42f;
      Vec2 p[3]={{xx-r*0.16f,-r*0.65f},{xx,-r*1.2f},{xx+r*0.16f,-r*0.65f}};
      fillPoly(p,3,A(0x2e7d32,1));
    }
    DrawEllipse(0,0,r*1.05f,r*0.95f,A(col,1));
    DrawEllipse(r*0.7f,-r*0.35f,r*0.7f,r*0.62f,A(col,1));
    Vec2 mouth[3]={{r*0.25f,r*0.15f},{r*1.4f,r*0.05f},{r*0.25f,r*0.55f}};
    fillPoly(mouth,3,A(0xb71c1c,1));
    for(int k=0;k<4;k++){
      float xx=r*0.4f+k*r*0.25f;
      Vec2 tt[3]={{xx,r*0.15f},{xx+r*0.08f,r*0.38f},{xx+r*0.16f,r*0.15f}};
      fillPoly(tt,3,A(0xffffff,1));
    }
    DrawEllipse(r*0.8f,-r*0.5f,r*0.22f,r*0.24f,A(0xffffff,1));
    DrawCircle(r*0.88f,-r*0.48f,r*0.1f,A(0x212121,1));
    DrawLineEx((Vec2){r*0.5f,-r*0.8f},(Vec2){r*1.05f,-r*0.68f},3,A(0x1b5e20,1));
  } else if(tp==E_BOSS){
    Vec2 cape[6]={{-r*0.8f,-r*0.6f},{-r*1.35f,r*0.6f},{-r*0.55f,r*1.1f},{r*0.55f,r*1.1f},{r*1.35f,r*0.6f},{r*0.8f,-r*0.6f}};
    fillPoly(cape,6,A(0x28143c,0.55f));
    DrawCircleGradient(0,0,r,A(0xa5d6a7,1),A(col,1));
    DrawCircle(0,0,r,A(dark,0.3f));
    for(int k=0;k<5;k++){
      float a=-PI*0.85f+k*0.42f;
      Vec2 p[3]={{cosf(a)*r*0.95f,sinf(a)*r*0.95f},{cosf(a+0.1f)*r*1.45f,sinf(a+0.1f)*r*1.45f},{cosf(a+0.2f)*r*0.95f,sinf(a+0.2f)*r*0.95f}};
      fillPoly(p,3,A(0x2e7d32,1));
    }
    Vec2 crown[7]={{-r*0.5f,-r*1.05f},{-r*0.35f,-r*1.5f},{-r*0.15f,-r*1.15f},{0,-r*1.62f},{r*0.15f,-r*1.15f},{r*0.35f,-r*1.5f},{r*0.5f,-r*1.05f}};
    fillPoly(crown,7,A(0xffd54f,1));strokePoly(crown,7,1.5f,A(0xf9a825,1));
    DrawEllipse(-r*0.38f,-r*0.2f,r*0.28f,r*0.32f,A(0xffffff,1));
    DrawEllipse(r*0.38f,-r*0.2f,r*0.28f,r*0.32f,A(0xffffff,1));
    DrawCircle(-r*0.3f,-r*0.18f,r*0.14f,A(0xb71c1c,1));
    DrawCircle(r*0.46f,-r*0.18f,r*0.14f,A(0xb71c1c,1));
    DrawLineEx((Vec2){-r*0.68f,-r*0.52f},(Vec2){-r*0.16f,-r*0.34f},3,A(0x1b5e20,1));
    DrawLineEx((Vec2){r*0.68f,-r*0.52f},(Vec2){r*0.16f,-r*0.34f},3,A(0x1b5e20,1));
    DrawEllipse(0,r*0.42f,r*0.38f,r*0.26f,A(0x4a0f0a,1));
    Vec2 f1[3]={{-r*0.2f,r*0.24f},{-r*0.06f,r*0.46f},{-r*0.32f,r*0.4f}};
    Vec2 f2[3]={{r*0.2f,r*0.24f},{r*0.06f,r*0.46f},{r*0.32f,r*0.4f}};
    fillPoly(f1,3,A(0xffffff,1));fillPoly(f2,3,A(0xffffff,1));
  }
  /* 变体标记 */
  if(e->variant==1){
    DrawCircle(-r*0.62f,-r*0.68f,2.3f,A(0xffffff,0.8f));
    DrawCircle(r*0.62f,-r*0.68f,2.3f,A(0xffffff,0.8f));
  } else if(e->variant==2){
    DrawCircle(0,-r*1.42f,3.2f,A(0xffd54f,1));
    ringLine(0,-r*1.42f,3.2f,A(0xfff8e1,1),1.2f,0,2*PI);
  }
  rlPopMatrix();

  if(e->hurt>0.2f){
    gAlpha=fminf(1,e->hurt*1.4f);
    textC("!",0,-r-30,14,A(0xff7043,1));
    gAlpha=1;
  }
  if(e->hitFlash>0){gAlpha=e->hitFlash*0.75f;DrawCircle(0,0,r*1.02f,A(0xffffff,1));gAlpha=1;}
  if(e->slowT>0){
    ringLine(0,0,r+5,A(0x81d4fa,0.9f),2,0,2*PI);
    for(int k=0;k<3;k++){
      float a=e->wob*0.3f+k*2.1f,x=cosf(a)*(r+5),y=sinf(a)*(r+5);
      Vec2 p[3]={{x,y-4},{x+3,y+2},{x-3,y+2}};fillPoly(p,3,A(0xb3e5fc,0.9f));
    }
  }
  float bw=r*2.2f,hpr=fmaxf(0,e->hp/e->maxHp),by=-r-16;
  DrawRectangleRounded((Rectangle){-bw/2-1,by-1,bw+2,6},0.4f,8,A(0x000000,0.5f));
  unsigned int hc=hpr>0.5f?0x66bb6a:(hpr>0.25f?0xffa726:0xef5350);
  DrawRectangleRounded((Rectangle){-bw/2,by,bw*hpr,4},0.4f,8,A(hc,1));
  if(e->shieldMax>0&&e->shield>0)
    DrawRectangleRounded((Rectangle){-bw/2,by-6,bw*(e->shield/e->shieldMax),3},0.4f,8,A(0x4fc3f7,0.95f));
  rlPopMatrix();
}

/* ---------- 子弹 / 特效 / 飘字 ---------- */
static void drawBullets(void){
  for(int i=0;i<MAXB;i++){
    Bullet*b=&G.bullets[i];if(!b->alive)continue;
    if(b->tn>1){
      BeginBlendMode(BLEND_ADDITIVE);
      for(int k=0;k<b->tn-1;k++){
        float a=((float)k/b->tn);
        unsigned int bc=b->type==T_BOTTLE?0x4fc3f7:(b->type==T_POISON?0xaed581:0xffee58);
        DrawLineEx((Vec2){b->tx[k],b->ty[k]},(Vec2){b->tx[k+1],b->ty[k+1]},1+a*7,A(bc,a*0.55f));
      }
      EndBlendMode();
    }
    if(b->type==T_BOTTLE){
      DrawCircleGradient((int)b->x,(int)b->y,8,A(0xffffff,1),A(0x29b6f6,0));
      DrawCircle((int)b->x,(int)b->y,3,A(0xe1f5fe,1));
    } else if(b->type==T_POISON){
      DrawCircleGradient((int)b->x,(int)b->y,9,A(0xf1f8e9,1),A(0x7cb342,0));
      DrawCircle((int)b->x,(int)b->y,3,A(0xdcedc8,1));
    } else {
      DrawCircleGradient((int)b->x,(int)b->y,10,A(0xffffff,1),A(0xfdd835,0));
      DrawPoly((Vec2){b->x,b->y},5,7,G.time*0.03f*R2D,A(0xfff9c4,1));
    }
  }
}
static void drawEffects(void){
  BeginBlendMode(BLEND_ADDITIVE);
  for(int i=0;i<MAXF;i++){
    Effect*f=&G.effects[i];if(!f->alive||f->t<0)continue;
    float k=fminf(1,f->t/f->dur),inv=1-k;
    int kind=f->kind;
    if(kind==7){ /* dust */
      EndBlendMode();gAlpha=inv*0.42f;
      float R=(f->range>0?f->range:9)*(0.5f+k*1.3f);
      DrawCircle((int)f->x,(int)(f->y-k*6),R,A(f->color,1));
      gAlpha=1;BeginBlendMode(BLEND_ADDITIVE);
    } else if(kind==2){ /* ring */
      float R=(f->range>0?f->range:60)*(0.35f+k*0.75f);
      gAlpha=inv*0.9f;ringLine(f->x,f->y,R,A(f->color,1),3+inv*5,0,2*PI);
      gAlpha=inv*0.35f;ringLine(f->x,f->y,R*0.8f,A(f->color,1),1,0,2*PI);
      gAlpha=1;
    } else if(kind==1){ /* bolt */
      gAlpha=inv;
      float dx=f->x2-f->x,dy=f->y2-f->y;
      Vec2 pts[6];int pn=0;pts[pn++]=(Vec2){f->x,f->y};
      for(int s=1;s<4;s++){
        float tt=(float)s/4,jitter=sinf(s*12.9f+f->x*0.1f)*0.5f*8;
        pts[pn++]=(Vec2){f->x+dx*tt-dy*0.06f+jitter,f->y+dy*tt+dx*0.06f+jitter};
      }
      pts[pn++]=(Vec2){f->x2,f->y2};
      strokePoly(pts,pn,3.5f*inv+1,A(f->color,1));
      strokePoly(pts,pn,1.2f,A(0xffffff,0.5f));
      gAlpha=1;
    } else if(kind==0){ /* flame */
      float R=(f->range>0?f->range:90)*(0.3f+k*0.8f);
      gAlpha=inv*0.85f;
      for(int i=0;i<10;i++){
        float a=i*PI/5+k*0.6f;
        ringLine(f->x,f->y,R,A(i%2?f->color:0xfff3e0,1),4*inv+1,a,a+0.35f);
      }
      gAlpha=1;
    } else if(kind==8){ /* slash */
      float R=(f->range>0?f->range:110)*1.02f;
      gAlpha=inv;
      for(int i=0;i<3;i++){
        float a0=G.time*3+i*2.1f+k*4;
        ringLine(f->x,f->y,R,A(f->color,1),6*inv+2,a0,a0+0.9f);
      }
      gAlpha=1;
    } else if(kind==3){ /* spark */
      gAlpha=inv;float R=(f->range>0?f->range:26)*(0.3f+k);
      for(int i=0;i<7;i++){
        float a=i*2*PI/7+0.3f;
        DrawCircle((int)(f->x+cosf(a)*R),(int)(f->y+sinf(a)*R),2.6f*inv+0.6f,A(f->color,1));
      }
      gAlpha=1;
    } else if(kind==4){ /* hit */
      gAlpha=inv*0.9f;
      float R=16*(0.4f+k);
      DrawCircleGradient((int)f->x,(int)f->y,R,A(0xffffff,1),A(0xffffff,0));
      DrawCircle((int)f->x,(int)f->y,R*0.4f,A(f->color,0.6f));
      gAlpha=1;
    } else if(kind==5){ /* muzzle */
      gAlpha=inv;float R=(f->range>0?f->range:14)*(0.5f+k);
      DrawCircleGradient((int)f->x,(int)f->y,R,A(0xffffff,1),A(0xffffff,0));
      DrawCircle((int)f->x,(int)f->y,R*0.35f,A(f->color,0.9f));
      for(int i=0;i<4;i++){
        float a=i*PI/2+0.4f;
        DrawLineEx((Vec2){f->x+cosf(a)*R*0.3f,f->y+sinf(a)*R*0.3f},(Vec2){f->x+cosf(a)*R*1.5f,f->y+sinf(a)*R*1.5f},2*inv,A(0xffffff,1));
      }
      gAlpha=1;
    } else if(kind==6){ /* puff */
      gAlpha=inv*0.8f;float R=(f->range>0?f->range:20),rr=R*(0.3f+k*0.5f);
      for(int i=0;i<5;i++){
        float a=i*2*PI/5;
        DrawCircle((int)(f->x+cosf(a)*R*k*0.8f),(int)(f->y+sinf(a)*R*k*0.8f-k*8),rr,A(f->color,1));
      }
      gAlpha=1;
    }
  }
  EndBlendMode();
}
static void drawFloats(void){
  for(int i=0;i<MAXT;i++){
    FloatText*f=&G.floats[i];if(!f->alive)continue;
    float k=f->t/f->dur;
    gAlpha=fmaxf(0,1-k*k);
    float size=f->kind==0?13:(f->kind==2?22:15);
    /* 描边 */
    textC(f->text,f->x+1,f->y+1,size,A(0x000000,0.55f));
    textC(f->text,f->x,f->y,size,A(f->color,1));
    gAlpha=1;
  }
}
static void drawMenu(void){
  if(!menuOpen)return;
  Vec2 s=SLOTS[menu.slot];
  for(int i=0;i<menu.n;i++){
    MenuOpt*o=&menu.opts[i];
    int hov=dist2(mouseV.x,mouseV.y,o->x,o->y)<o->r*o->r;
    DrawLineEx(s,(Vec2){o->x,o->y},2,A(0xffffff,0.35f));
    DrawCircle((int)o->x,(int)o->y,hov?o->r+3:o->r,A(0xffffff,hov?0.98f:0.82f));
    ringLine(o->x,o->y,hov?o->r+3:o->r,A(TOWERS[o->type].color,1),2.5f,0,2*PI);
    char label[8];
    snprintf(label,sizeof(label),"%s",TOWERS[o->type].name);
    textC(label,o->x,o->y-4,12,A(0x333333,1));
    char cost[12];snprintf(cost,sizeof(cost),"%d",TOWERS[o->type].cost);
    textC(cost,o->x,o->y+11,10,A(0xc0392b,1));
    addBtn(o->x-o->r,o->y-o->r,o->r*2,o->r*2,B_BUILD,o->type);
  }
  textC("炮塔按金币从低到高排列 · 点击建造",W/2,H-10,12,A(0x000000,0.6f));
}

/* ---------- 空槽位 ---------- */
static void drawSlots(void){
  for(int i=0;i<NSLOTS;i++){
    if(G.towers[i]||obstacleAt(i))continue;
    Vec2 s=SLOTS[i];int hov=hoverSlot==i;
    DrawCircle((int)s.x,(int)s.y,22,A(0xffffff,hov?0.42f:0.2f));
    dashedCircle(s.x,s.y,22,A(0xffffff,hov?0.85f:0.45f),5,5,2);
    textC("+",s.x,s.y,18,A(0xffffff,0.75f));
  }
}

/* ---------- 主绘制流程 ---------- */
static void drawWorld(void){
  /* 背景渐变 */
  gradRectV(0,0,(int)W,(int)H,A(0x93d05a,1),A(0x5e9c34,1));
  /* 草地纹理 */
  for(int i=0;i<110;i++){
    float x=(i*211+((i*i)%97)*7)%1080,y=(i*137+((i*37)%61)*9)%720;
    if(i%3==0)DrawRectangle((int)x,(int)y,10+(i%5)*3,2,A(0xffffff,0.09f));
    else DrawRectangle((int)x,(int)y,10+(i%5)*3,2,A(0x2e5e14,0.12f));
  }
  for(int i=0;i<26;i++){
    float x=(i*293+50)%W,y=(i*173+30)%H;
    unsigned int fc=(i%3==0)?0xfff59d:((i%3==1)?0xffffff:0xffccbc);
    DrawCircle((int)x,(int)y,3,A(fc,0.55f));
  }
  drawDecor();
  rlPushMatrix();
  if(G.shake>0)rlTranslatef((frnd()-0.5f)*G.shake,(frnd()-0.5f)*G.shake,0);
  drawPath();
  drawSlots();
  drawObstacles();
  drawCarrot(CARROT.x,CARROT.y);
  for(int i=0;i<NSLOTS;i++) if(G.towers[i]) drawTower(G.towers[i]);
  /* 按 y 排序怪物 */
  Enemy* sorted[MAXE];int n=0;
  for(int i=0;i<MAXE;i++) if(G.enemies[i].alive) sorted[n++]=&G.enemies[i];
  for(int i=1;i<n;i++){Enemy*key=sorted[i];int j=i-1;while(j>=0&&enemyPos(sorted[j]).y>enemyPos(key).y){sorted[j+1]=sorted[j];j--;}sorted[j+1]=key;}
  for(int i=0;i<n;i++)drawEnemy(sorted[i]);
  drawBullets();
  drawEffects();
  drawFloats();
  drawMenu();
  rlPopMatrix();

  /* 横幅 */
  if(G.levelBanner>0){
    float a=fminf(1,G.levelBanner);gAlpha=a;
    DrawRectangle(0,50,(int)W,110,A(0x000000,0.45f));
    char tmp[64];snprintf(tmp,sizeof(tmp),"第 %d 关 开启！",G.level);
    textC(tmp,W/2,92,44,A(0xffd54f,1));
    textC("怪物更强大了 · 炮塔不会自动回血",W/2,132,17,A(0xffffff,1));
    gAlpha=1;
  } else if(G.waveBanner>0){
    float a=fminf(1,G.waveBanner);gAlpha=a;
    DrawRectangle(0,66,(int)W,78,A(0x000000,0.4f));
    char tmp[80];snprintf(tmp,sizeof(tmp),"第 %d 关 · 第 %d 波来袭！",G.level,G.wave);
    textC(tmp,W/2,105,32,A(0xffffff,1));
    gAlpha=1;
  } else if(!G.waveActive&&!G.over&&running){
    DrawRectangle((int)(W/2-110),8,220,30,A(0x000000,0.35f));
    char tmp[48];snprintf(tmp,sizeof(tmp),"下一波 %d 秒…",(int)ceilf(G.nextWaveTimer));
    textC(tmp,W/2,23,17,A(0xffffff,1));
  }
}

/* ---------- 顶部 HUD ---------- */
static void drawTopbar(void){
  DrawRectangle(0,0,(int)W,TOPBAR_H,(Color){32,44,52,255});
  DrawLineEx((Vec2){0,TOPBAR_H-1},(Vec2){W,TOPBAR_H-1},1,A(0xffffff,0.12f));
  char tmp[96];
  snprintf(tmp,sizeof(tmp),"萝卜 %d/10",G.carrotHp);
  textL(tmp,14,12,17,A(0xff8a80,1));
  snprintf(tmp,sizeof(tmp),"金币 %d",G.gold);
  textL(tmp,150,12,17,A(0xffd54f,1));
  snprintf(tmp,sizeof(tmp),"关卡 %d/%d",G.level,TOTAL_LEVELS);
  textL(tmp,300,12,17,A(0xffffff,1));
  snprintf(tmp,sizeof(tmp),"第 %d/%d 波",G.wave,WAVES_PER_LEVEL);
  textL(tmp,450,12,17,A(0xb3e5fc,1));
  /* 按钮 */
  const char*labels[5]={"换装扮","选关",speed==2?"快进x2":"快进x1",paused?"继续":"暂停",muted?"静音中":"音效开"};
  int ids[5]={B_OUTFIT,B_LEVEL,B_SPEED,B_PAUSE,B_MUTE};
  float bx=620;
  for(int i=0;i<5;i++){
    float bw=(i==2||i==4)?86:70;
    Color bg=(ids[i]==B_PAUSE&&paused)?A(0x607d8b,1):A(0xf57c00,1);
    DrawRectangleRounded((Rectangle){bx,7,bw,TOPBAR_H-14},0.3f,8,bg);
    textC(labels[i],bx+bw/2,TOPBAR_H/2,14,A(0xffffff,1));
    /* 顶部栏绘制在屏幕坐标，但按钮在画布坐标里命中，需减去 TOPBAR_H */
    addBtn(bx,7-TOPBAR_H,bw,TOPBAR_H-14,ids[i],0);
    bx+=bw+8;
  }
}

/* ============================================================================
 *  文字工具（raylib 无 emoji 彩色字，界面文字用中文替代原版 emoji）
 * ========================================================================== */
static void textC(const char *s,float cx,float cy,float size,Color c){
  Vector2 m=MeasureTextEx(gFont,s,size,1);
  DrawTextEx(gFont,s,(Vec2){cx-m.x/2,cy-m.y/2},size,1,c);
}
static void textL(const char *s,float x,float y,float size,Color c){
  DrawTextEx(gFont,s,(Vec2){x,y-size/2-2},size,1,c);
}
static void textBox(const char*s,float x,float y,float w,float h,float size,Color c){
  Vector2 m=MeasureTextEx(gFont,s,size,1);
  DrawTextEx(gFont,s,(Vec2){x+(w-m.x)/2,y+(h-m.y)/2},size,1,c);
}

/* ============================================================================
 *  界面
 * ========================================================================== */
static void drawButton(const char*label,float x,float y,float w,float h,int id,int arg,
                       unsigned int bg1,unsigned int bg2,float size){
  DrawRectangleGradientV((int)x,(int)y,(int)w,(int)h,A(bg1,1),A(bg2,1));
  rrLines((Rectangle){x,y,w,h},0.25f,8,A(0xffffff,0.25f));
  textBox(label,x,y,w,h,size,A(0xffffff,1));
  addBtn(x,y,w,h,id,arg);
}
static void drawOverlayBg(void){
  DrawRectangle(0,0,(int)W,(int)H,A(0x081014,0.78f));
}
static void drawStartScreen(void){
  drawOverlayBg();
  textC("保卫萝卜",W/2,95,52,A(0xffffff,1));
  const char*lines[]={
    "怪物们想吃掉大萝卜！点击草地上的空槽位建造炮塔，",
    "点击已建炮塔可以 升级 / 更换 / 出售，等级越高攻击和血量越强。",
    "每关 20 波，一波比一波多、一波比一波强，打完即结算。",
    "部分槽位被 巨石 / 大树 / 荆棘 / 水晶 挡住，让炮塔打碎即可解锁。",
    "第 10 波起怪物会拆塔，且炮塔不会自动回血；每种单位都有独特音效。",
    "共 15 关，关卡之间由你决定何时继续。"
  };
  for(int i=0;i<6;i++) textC(lines[i],W/2,165+i*30,16,A(0xffffff,0.92f));
  drawButton("选 择 关 卡",W/2-130,382,260,58,B_START,0,0xffb74d,0xf57c00,22);
  drawButton("给萝卜换装扮",W/2-100,456,200,42,B_COVER_OUTFIT,0,0x607d8b,0x37474f,15);
}
static const char*diffLabel(int lv){
  if(lv<=3)return "★ 新手";
  if(lv<=7)return "★★ 普通";
  if(lv<=11)return "★★★ 困难";
  return "★★★★ 地狱";
}
static void drawLevelSelect(void){
  drawOverlayBg();
  textC("选择关卡",W/2,52,40,A(0xffffff,1));
  textC("共 15 关，每关 20 波，越往后怪物血量越高、初始金币越多。",W/2,95,15,A(0xffffff,0.9f));
  textC("第 10 波起怪物会攻击炮塔，炮塔不会自动回血，被拆后需重建。",W/2,118,15,A(0xffffff,0.9f));
  /* 5 列 3 行 */
  float cw=150,ch=112,gap=12,totalW=5*cw+4*gap,sx=(W-totalW)/2,sy=145;
  for(int lv=1;lv<=TOTAL_LEVELS;lv++){
    int r=(lv-1)/5,c=(lv-1)%5;
    float x=sx+c*(cw+gap),y=sy+r*(ch+gap);
    DrawRectangleGradientV((int)x,(int)y,(int)cw,(int)ch,A(0xffffff,0.16f),A(0xffffff,0.07f));
    rrLines((Rectangle){x,y,cw,ch},0.1f,8,A(0xffffff,0.22f));
    char tmp[64];
    snprintf(tmp,sizeof(tmp),"%d",lv);
    textC(tmp,x+cw/2,y+26,26,A(0xffffff,1));
    textC(diffLabel(lv),x+cw/2,y+52,12,A(0xffffff,0.75f));
    int st=bestStars[lv];
    char stars[16];stars[0]=0;
    for(int i=0;i<3;i++) strcat(stars,i<st?"★":"☆");
    textC(stars,x+cw/2,y+74,15,A(0xffd54f,1));
    snprintf(tmp,sizeof(tmp),"初始 %d 金",startGold(lv));
    textC(tmp,x+cw/2,y+94,11,A(0xffffff,0.7f));
    addBtn(x,y,cw,ch,B_LVCARD,lv);
  }
  drawButton("返回封面",W/2-80,H-52,160,38,B_LVBACK,0,0x607d8b,0x37474f,15);
}
static void drawWardrobe(void){
  drawOverlayBg();
  textC("萝卜衣橱",W/2,95,44,A(0xffffff,1));
  textC("挑一套喜欢的装扮，游戏中也可以随时更换。",W/2,145,16,A(0xffffff,0.92f));
  float cw=150,ch=120,gap=14,totalW=4*cw+3*gap,sx=(W-totalW)/2,sy=195;
  for(int i=0;i<NOUTFIT;i++){
    int r=i/4,c=i%4;
    float x=sx+c*(cw+gap),y=sy+r*(ch+gap);
    int cur=(i==outfitId);
    DrawRectangleGradientV((int)x,(int)y,(int)cw,(int)ch,
      A(cur?0xffd54f:0xffffff,cur?0.22f:0.14f),A(0xffffff,0.06f));
    rrLines((Rectangle){x,y,cw,ch},0.1f,8,
      A(cur?0xffd54f:0xffffff,cur?0.9f:0.22f));
    /* 小萝卜预览 */
    rlPushMatrix();rlTranslatef(x+cw/2,y+42,0);rlScalef(0.62f,0.62f,1);
    Vec2 body[9]={{-23,-24},{-26,0},{-14,30},{0,42},{14,30},{26,0},{23,-24},{0,-36},{-12,-31}};
    fillPoly(body,9,A(OUTFITS[i].c[0],1));
    fillPoly(body,9,A(OUTFITS[i].c[3],0.3f));
    DrawEllipse(-8,-9,3,4,A(0x5d2c0d,1));DrawEllipse(8,-9,3,4,A(0x5d2c0d,1));
    drawOutfit(i);
    rlPopMatrix();
    textC(OUTFITS[i].name,x+cw/2,y+86,15,A(0xffffff,1));
    textC(cur?"使用中":"点击换装",x+cw/2,y+106,11,A(cur?0xffd54f:0xffffff,cur?1:0.65f));
    addBtn(x,y,cw,ch,B_OUTFIT_CARD,i);
  }
  drawButton("完 成",W/2-90,H-62,180,44,B_WD_DONE,0,0x4caf50,0x2e7d32,19);
}
static void drawEndScreen(void){
  drawOverlayBg();
  int allClear=(G.level>=TOTAL_LEVELS);
  if(G.win){
    char tmp[80];
    snprintf(tmp,sizeof(tmp),allClear?"全部通关！萝卜保卫成功！":"第 %d 关 · 通关成功！",G.level);
    textC(tmp,W/2,110,42,A(0xffd54f,1));
  } else {
    textC("萝卜被吃掉了…",W/2,110,42,A(0xff8a80,1));
  }
  if(G.win){
    int st=starsForHp();char s[16];s[0]=0;
    for(int i=0;i<3;i++)strcat(s,i<st?"★":"☆");
    textC(s,W/2,180,52,A(0xffd54f,1));
  } else textC("×",W/2,180,52,A(0xff5252,1));
  char info[200];
  if(G.win){
    snprintf(info,sizeof(info),"第 %d 关 20 波全部守住，萝卜剩余血量 %d/10%s",
      G.level,G.carrotHp,allClear?"　你已通关全部关卡！":"　选择下一关继续，或回选关自由挑选");
  } else {
    snprintf(info,sizeof(info),"倒在第 %d 关 · 第 %d 波，再试一次吧！",G.level,G.wave);
  }
  textC(info,W/2,250,16,A(0xffffff,0.92f));
  float by=310;
  if(G.win&&!allClear)
    drawButton("挑 战 下 一 关",W/2-260,by,170,52,B_NEXT,0,0xffb74d,0xf57c00,18);
  drawButton("再 来 一 局",W/2-85,by,170,52,B_RESTART,0,0xffb74d,0xf57c00,18);
  drawButton("返 回 选 关",W/2+90,by,170,52,B_ENDLEVEL,0,0x607d8b,0x37474f,18);
}

/* ---------- 炮塔操作面板 ---------- */
static void drawTowerPanel(void){
  if(sel<0||sel>=NSLOTS||!G.towers[sel])return;
  Tower*t=G.towers[sel];
  float pw=266,ph=panelMode==0?206:250;
  float px=clampf(t->x-pw/2,6,W-pw-6);
  float py=t.y+30+ph>H-6?fmaxf(6,t.y-ph-26):t.y+30;
  py=clampf(py,6,H-ph-6);
  DrawRectangleRounded((Rectangle){px,py,pw,ph},0.07f,10,A(0x202a32,0.97f));
  rrLines((Rectangle){px,py,pw,ph},0.07f,10,A(0xffffff,0.16f));
  float cx=px+pw/2;
  if(panelMode==0){
    textC(TOWERS[t->type].name,px+70,py+20,15,A(0xffffff,1));
    char tmp[32];snprintf(tmp,sizeof(tmp),"Lv.%d",t->lv);
    DrawRectangleRounded((Rectangle){px+128,py+10,44,20},0.3f,8,A(0xffd54f,1));
    textBox(tmp,px+128,py+10,44,20,11,A(0x3e2723,1));
    textC("×",px+pw-16,py+18,16,A(0xffffff,0.55f));
    addBtn(px+pw-28,py+6,24,24,B_CLOSE,0);
    float sd=towerStatsDmg(t->type,t->lv),sr=towerStatsRange(t->type,t->lv),rate=towerStatsRate(t->type,t->lv);
    snprintf(tmp,sizeof(tmp),"伤害 %d   射程 %d   攻速 %.1f/秒",(int)sd,(int)sr,1/rate);
    textC(tmp,cx,py+48,11,A(0xb0bec5,1));
    snprintf(tmp,sizeof(tmp),"血量 %d/%d",(int)ceilf(t->hp),t->maxHp);
    textC(tmp,cx,py+66,11,A(0xb0bec5,1));
    if(t->lv>=MAXLV){
      drawButton("★ 已满级",px+12,py+82,pw-24,34,B_UP,-1,0x2e7d32,0x1b5e20,13);
    } else {
      int uc=upCost(t->type,t->lv);
      snprintf(tmp,sizeof(tmp),"升级 Lv.%d（%d金）  %d→%d",t->lv+1,uc,(int)sd,(int)towerStatsDmg(t->type,t->lv+1));
      drawButton(tmp,px+12,py+82,pw-24,34,B_UP,uc,G.gold>=uc?0x66bb6a:0x455a64,G.gold>=uc?0x2e7d32:0x37474f,12);
    }
    drawButton("更换其他炮塔（保留等级）",px+12,py+122,pw-24,34,B_SWAP,0,0x42a5f5,0x1565c0,13);
    int sv=sellValue(t);
    snprintf(tmp,sizeof(tmp),"出售并拆除  +%d 金",sv);
    drawButton(tmp,px+12,py+162,pw-24,34,B_SELL,0,0xffa726,0xef6c00,13);
    textC("出售返还 70% 投入",cx,py+192,10,A(0x90a4ae,1));
  } else {
    textC("更换为…",px+60,py+18,15,A(0xffffff,1));
    char tmp[16];snprintf(tmp,sizeof(tmp),"Lv.%d",t->lv);
    textC(tmp,px+150,py+18,12,A(0xffd54f,1));
    textC("↩",px+pw-16,py+18,16,A(0xffffff,0.55f));
    addBtn(px+pw-28,py+6,24,24,B_PANELBACK,0);
    float gx=px+10,gy=py+32,iw=(pw-30)/2,ih=42;
    for(int i=0;i<NTOWER;i++){
      int r=i/2,c=i%2;
      float x=gx+c*(iw+8),y=gy+r*(ih+6);
      if(i==t->type){
        DrawRectangleRounded((Rectangle){x,y,iw,ih},0.15f,8,A(0xffd54f,0.16f));
        rrLines((Rectangle){x,y,iw,ih},0.15f,8,A(0xffd54f,0.9f));
        snprintf(tmp,sizeof(tmp),"%s 当前",TOWERS[i].name);
        textBox(tmp,x,y,iw,ih,12,A(0xffffff,1));
        continue;
      }
      int diff=swapCost(t,i);int ok=G.gold>=diff;
      DrawRectangleRounded((Rectangle){x,y,iw,ih},0.15f,8,A(0xffffff,ok?0.14f:0.05f));
      rrLines((Rectangle){x,y,iw,ih},0.15f,8,A(0xffffff,ok?0.2f:0.08f));
      snprintf(tmp,sizeof(tmp),"%s",TOWERS[i].name);
      textC(tmp,x+iw/2,y+12,12,A(ok?0xffffff:0xffffff,ok?1:0.45f));
      snprintf(tmp,sizeof(tmp),diff>0?"补 %d 金":(diff<0?"退 %d 金":"免费"),diff>0?diff:(diff<0?-diff:0));
      textC(tmp,x+iw/2,y+28,10,A(0xffd54f,ok?1:0.45f));
      if(ok)addBtn(x,y,iw,ih,B_PICK,i);
    }
  }
}

/* ============================================================================
 *  输入
 * ========================================================================== */
static void openBuildMenu(int slot){
  if(obstacleAt(slot))return;
  menu.slot=slot;menu.n=NTOWER;
  Vec2 s=SLOTS[slot];
  float baseAng;
  if(s.y<190)baseAng=PI/2;
  else if(s.y>H-150)baseAng=-PI/2;
  else if(s.x<180)baseAng=0;
  else if(s.x>W-180)baseAng=PI;
  else baseAng=-PI/2;
  const float R=86;
  for(int i=0;i<menu.n;i++){
    float ang=baseAng+(i-(menu.n-1)/2.0f)*0.46f;
    menu.opts[i].x=clampf(s.x+cosf(ang)*R,30,W-30);
    menu.opts[i].y=clampf(s.y+sinf(ang)*R,30,H-30);
    menu.opts[i].r=19;menu.opts[i].type=i;
  }
  menuOpen=1;
}
static void handleInput(void){
  Vector2 mp=GetMousePosition();
  mouseV.x=mp.x;mouseV.y=mp.y-TOPBAR_H; /* 转换到画布坐标 */
  /* hover */
  hoverSlot=-1;
  if(screen==3&&running&&!paused){
    for(int i=0;i<NSLOTS;i++){
      float d=sqrtf(dist2(mouseV.x,mouseV.y,SLOTS[i].x,SLOTS[i].y));
      if(d<24&&!G.towers[i]&&!obstacleAt(i))hoverSlot=i;
    }
  }
  if(!IsMouseButtonPressed(MOUSE_LEFT_BUTTON))return;
  int mx=(int)mp.x,my=(int)mouseV.y;
  for(int i=0;i<nBtn;i++){
    Btn*b=&btns[i];
    if(mx>=b->x&&mx<=b->x+b->w&&my>=b->y&&my<=b->y+b->h){
      switch(b->id){
        case B_OUTFIT: case B_COVER_OUTFIT:
          wardrobePrev=screen;wardrobePrevPaused=paused;
          paused=1;screen=2;menuOpen=0;hidePanel();break;
        case B_LEVEL: case B_LVBACK: showLevelSelect();break;
        case B_SPEED: speed=speed==1?2:1;break;
        case B_PAUSE: if(running){paused=!paused;if(paused){menuOpen=0;hidePanel();}}break;
        case B_MUTE: muted=!muted;break;
        case B_START: showLevelSelect();break;
        case B_LVCARD: beginGame(b->arg);break;
        case B_OUTFIT_CARD: outfitId=b->arg;writeSave();beep(880,0.08f,2,0.05f);break;
        case B_WD_DONE: screen=wardrobePrev;paused=wardrobePrevPaused;break;
        case B_NEXT: beginGame(G.level+1>TOTAL_LEVELS?TOTAL_LEVELS:G.level+1);break;
        case B_RESTART: beginGame(G.level);break;
        case B_ENDLEVEL: showLevelSelect();break;
        case B_BUILD: buildTower(menu.slot,b->arg);menuOpen=0;break;
        case B_UP: if(b->arg>=0)upgradeTower(sel);break;
        case B_SWAP: panelMode=1;break;
        case B_SELL: {int k=sel;hidePanel();sellTower(k);}break;
        case B_CLOSE: hidePanel();break;
        case B_PANELBACK: panelMode=0;break;
        case B_PICK: swapTower(sel,b->arg);panelMode=0;break;
      }
      return;
    }
  }
  /* 画布点选（仅游戏中） */
  if(screen!=3||!running||paused)return;
  if(menuOpen){
    for(int i=0;i<menu.n;i++){
      MenuOpt*o=&menu.opts[i];
      if(dist2(mx,my,o->x,o->y)<o->r*o->r){ buildTower(menu.slot,o->type);menuOpen=0;return; }
    }
    if(dist2(mx,my,SLOTS[menu.slot].x,SLOTS[menu.slot].y)<24*24){return;}
    menuOpen=0;
  }
  int hit=-1;
  for(int i=0;i<NSLOTS;i++){
    if(dist2(mx,my,SLOTS[i].x,SLOTS[i].y)<26*26)hit=i;
  }
  if(hit>=0){
    if(G.towers[hit])showPanel(hit);
    else if(obstacleAt(hit)){
      Obstacle*o=obstacleAt(hit);
      char tmp[64];snprintf(tmp,sizeof(tmp),"%s %d/%d",OBSDEF[o->type].name,(int)ceilf(o->hp),(int)o->maxHp);
      flt(o->x,o->y-52,tmp,0xffd180,2);
      flt(o->x,o->y-74,"先让炮塔清除障碍",0xb0bec5,2);
      beep(180,0.06f,1,0.022f);
    } else { hidePanel();openBuildMenu(hit); }
    return;
  }
  hidePanel();
}

/* ============================================================================
 *  字体 / 主循环
 * ========================================================================== */
static void loadFont(void){
  const char*paths[]={
    "C:/Windows/Fonts/msyh.ttc",
    "C:/Windows/Fonts/simhei.ttf",
    "C:/Windows/Fonts/msyhbd.ttc",
    "C:/Windows/Fonts/Deng.ttf"
  };
  for(int i=0;i<4;i++){
    gFont=LoadFontEx(paths[i],26,NULL,0);
    if(gFont.texture.id!=0&&gFont.glyphCount>500){SetTextureFilter(gFont.texture,TEXTURE_FILTER_BILINEAR);return;}
  }
  gFont=GetFontDefault(); /* 兜底：不含中文，但程序可运行 */
}

int main(void){
  srand((unsigned int)time(NULL));
  InitWindow((int)W,(int)WIN_H,"保卫萝卜 Carrot Defense - C版");
  SetTargetFPS(60);
  InitAudioDevice();
  loadFont();
  initPath();
  loadSave();
  memset(tsounds,0,sizeof(tsounds));
  newGame(1);
  running=0;screen=0;

  while(!WindowShouldClose()){
    float dt=fminf((float)GetFrameTime(),0.05f);
    /* 按钮在上一帧绘制时登记，先用它处理点击，再清空为本帧重新登记 */
    handleInput();
    nBtn=0;
    if(running&&!paused) for(int i=0;i<speed;i++) update(dt);
    audioCleanup();

    BeginDrawing();
    ClearBackground((Color){22,31,39,255});
    /* 世界（下移 TOPBAR_H） */
    rlPushMatrix();rlTranslatef(0,TOPBAR_H,0);
    drawWorld();
    if(screen==0)drawStartScreen();
    else if(screen==1)drawLevelSelect();
    else if(screen==2)drawWardrobe();
    else if(screen==3){ drawTowerPanel(); if(paused){drawOverlayBg();textC("已暂停",W/2,H/2,44,A(0xffffff,1));} }
    else if(screen==4)drawEndScreen();
    rlPopMatrix();
    drawTopbar();
    EndDrawing();
  }

  for(int i=0;i<96;i++) if(tsounds[i].used)UnloadSound(tsounds[i].s);
  for(int i=0;i<NSLOTS;i++) if(G.towers[i])free(G.towers[i]);
  UnloadFont(gFont);
  CloseAudioDevice();
  CloseWindow();
  return 0;
}

