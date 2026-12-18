/*
 * 水浒咸鱼传 · 好汉放置对战（C 语言控制台版）
 * 对照网页版 水浒咸鱼传.html 移植：好汉招募、升级升星、阵型、关卡战斗、
 * 自动跳关、放置收益与本地存档。
 *
 * 编译（Windows / MinGW）：
 *   gcc -std=c11 -O2 -Wall -Wextra -o shuihu.exe shuihu.c -lm
 * 运行：
 *   shuihu.exe
 */

#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <math.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#define HERO_COUNT 15
#define ENEMY_COUNT 7
#define FORMATION_COUNT 5
#define LINEUP_SIZE 5
#define MAX_UNITS 5
#define LOG_COUNT 12
#define SAVE_FILE "shuihu_save.txt"

/* 品质：数值越大品质越高 */
enum Rarity {
    RARITY_RARE = 0,   /* 稀有 */
    RARITY_EPIC = 1,   /* 史诗 */
    RARITY_LEGEND = 2  /* 传说 */
};

enum Position {
    POS_FRONT = 0,
    POS_CENTER = 1,
    POS_BACK = 2
};

enum SkillType {
    SKILL_SINGLE = 0,      /* 单体（随机目标） */
    SKILL_ALL,             /* 全体 */
    SKILL_MULTI,           /* 随机目标连击 */
    SKILL_LOWEST,          /* 生命最低单体 */
    SKILL_LOWEST_MULTI,    /* 生命最低连击 */
    SKILL_HEAL_ALL         /* 全体治疗 */
};

/* 好汉在数组中的固定顺序（存档也按这个顺序） */
enum HeroId {
    H_WUSONG = 0,
    H_LINCHONG,
    H_LUZHISHEN,
    H_LIKUI,
    H_HUSANNING,
    H_SONGJIANG,
    H_WUYONG,
    H_HUARONG,
    H_SHIJIN,
    H_SUNERNIANG,
    H_DAIZONG,
    H_SHIQIAN,
    H_BAISHENG,
    H_WANGYING,
    H_RUANXIAOE
};

/* 敌军在数组中的固定顺序 */
enum EnemyId {
    E_BANDIT = 0,
    E_SOLDIER,
    E_GUARD,
    E_FANGLA,
    E_BOSS_GAO,
    E_BOSS_TONG,
    E_BOSS_FANG
};

typedef struct {
    const char *name;
    const char *desc;
    int type;
    double mult;
    int hits;
    double pierce;      /* 0 表示不破防；大于 0 时按比例计算目标防御 */
    double stun;
    double buff;
    int speed_buff;
    double debuff;
    double lifesteal;
} Skill;

typedef struct {
    const char *name;
    const char *title;
    int rarity;
    const char *role;
    int hp;
    int atk;
    int def;
    int speed;
    Skill skill;
} HeroDef;

typedef struct {
    const char *name;
    int hp;
    int atk;
    int def;
    int speed;
    int boss;
} EnemyDef;

typedef struct {
    const char *name;
    const char *desc;
    int slots[LINEUP_SIZE];
    double atk_bonus;
    double def_bonus;
    double hp_bonus;
    double speed_bonus;
    double dodge_bonus;
    double front_atk_bonus;
    double back_atk_bonus;
} FormationDef;

typedef struct {
    int hp;
    int atk;
    int def;
    int speed;
    double dodge;
} Stats;

typedef struct {
    long long gold;
    long long yuanbao;
    long long tokens;

    int stage;
    int max_stage;
    int formation;
    int auto_next;

    int owned[HERO_COUNT];
    int level[HERO_COUNT];
    int star[HERO_COUNT];
    long long shards[HERO_COUNT];

    int lineup[LINEUP_SIZE];
    time_t last_idle;
    long long draws;
    long long wins;
} GameState;

typedef struct {
    int side;              /* 0 我方，1 敌方 */
    int pos;
    int hp;
    int max_hp;
    int atk;
    int def;
    int speed;
    int energy;
    int stun;
    double buff;
    double debuff;
    double dodge;
    int speed_buff;
    int alive;
    const Skill *skill;
    const char *name;
} Unit;

/* ============================ 静态数据 ============================ */

static const char *const RARITY_NAMES[] = {"稀有", "史诗", "传说"};
static const long long RARITY_SHARDS[] = {10, 20, 30};
static const char *const POS_NAMES[] = {"前排", "中排", "后排"};
static const int TARGET_WEIGHTS[] = {3, 2, 1};

static const Skill ENEMY_SKILL = {
    .name = "猛袭",
    .desc = "对单体造成 160% 攻击伤害。",
    .type = SKILL_SINGLE,
    .mult = 1.6
};

static const HeroDef HEROES[HERO_COUNT] = {
    {
        .name = "武松", .title = "打虎英雄", .rarity = RARITY_LEGEND, .role = "战士",
        .hp = 1320, .atk = 190, .def = 78, .speed = 96,
        .skill = {
            .name = "醉拳连环",
            .desc = "对随机敌人连续打出 3 拳，每拳造成 90% 攻击伤害。",
            .type = SKILL_MULTI, .mult = 0.9, .hits = 3
        }
    },
    {
        .name = "林冲", .title = "豹子头", .rarity = RARITY_LEGEND, .role = "刺客",
        .hp = 1090, .atk = 228, .def = 62, .speed = 108,
        .skill = {
            .name = "枪出如龙",
            .desc = "对单体造成 260% 攻击伤害，并无视目标部分防御。",
            .type = SKILL_SINGLE, .mult = 2.6, .pierce = 0.6
        }
    },
    {
        .name = "鲁智深", .title = "花和尚", .rarity = RARITY_LEGEND, .role = "坦克",
        .hp = 1720, .atk = 152, .def = 112, .speed = 78,
        .skill = {
            .name = "倒拔垂杨柳",
            .desc = "对全体敌人造成 130% 攻击伤害，40% 概率眩晕 1 回合。",
            .type = SKILL_ALL, .mult = 1.3, .stun = 0.4
        }
    },
    {
        .name = "李逵", .title = "黑旋风", .rarity = RARITY_LEGEND, .role = "战士",
        .hp = 1460, .atk = 208, .def = 84, .speed = 82,
        .skill = {
            .name = "排头儿砍",
            .desc = "抡起双斧，对全体敌人造成 150% 攻击伤害。",
            .type = SKILL_ALL, .mult = 1.5
        }
    },
    {
        .name = "扈三娘", .title = "一丈青", .rarity = RARITY_LEGEND, .role = "刺客",
        .hp = 1130, .atk = 212, .def = 66, .speed = 112,
        .skill = {
            .name = "日月双刀",
            .desc = "对生命最低的敌人连续造成 2 次 140% 攻击伤害。",
            .type = SKILL_LOWEST_MULTI, .mult = 1.4, .hits = 2
        }
    },
    {
        .name = "宋江", .title = "及时雨", .rarity = RARITY_EPIC, .role = "辅助",
        .hp = 1180, .atk = 132, .def = 76, .speed = 88,
        .skill = {
            .name = "呼保义",
            .desc = "为全体队友回复攻击力 220% 的生命，并提升 25% 攻击 2 回合。",
            .type = SKILL_HEAL_ALL, .mult = 2.2, .buff = 0.25
        }
    },
    {
        .name = "吴用", .title = "智多星", .rarity = RARITY_EPIC, .role = "法师",
        .hp = 980, .atk = 178, .def = 54, .speed = 100,
        .skill = {
            .name = "锦囊妙计",
            .desc = "对全体敌人造成 120% 攻击伤害，并降低其 15% 攻击 2 回合。",
            .type = SKILL_ALL, .mult = 1.2, .debuff = 0.15
        }
    },
    {
        .name = "花荣", .title = "小李广", .rarity = RARITY_EPIC, .role = "射手",
        .hp = 1010, .atk = 196, .def = 56, .speed = 110,
        .skill = {
            .name = "百步穿杨",
            .desc = "一箭射向生命最低的敌人，造成 280% 攻击伤害。",
            .type = SKILL_LOWEST, .mult = 2.8
        }
    },
    {
        .name = "史进", .title = "九纹龙", .rarity = RARITY_EPIC, .role = "战士",
        .hp = 1240, .atk = 172, .def = 70, .speed = 92,
        .skill = {
            .name = "九纹龙",
            .desc = "对单体造成 230% 攻击伤害，自身回复 30% 伤害的生命。",
            .type = SKILL_SINGLE, .mult = 2.3, .lifesteal = 0.3
        }
    },
    {
        .name = "孙二娘", .title = "母夜叉", .rarity = RARITY_EPIC, .role = "刺客",
        .hp = 1080, .atk = 168, .def = 62, .speed = 104,
        .skill = {
            .name = "蒙汗药",
            .desc = "对全体敌人造成 100% 攻击伤害，35% 概率眩晕 1 回合。",
            .type = SKILL_ALL, .mult = 1.0, .stun = 0.35
        }
    },
    {
        .name = "戴宗", .title = "神行太保", .rarity = RARITY_EPIC, .role = "辅助",
        .hp = 1120, .atk = 140, .def = 68, .speed = 118,
        .skill = {
            .name = "神行法",
            .desc = "全体队友回复攻击力 130% 生命，并提升 20% 速度 2 回合。",
            .type = SKILL_HEAL_ALL, .mult = 1.3, .speed_buff = 20
        }
    },
    {
        .name = "时迁", .title = "鼓上蚤", .rarity = RARITY_RARE, .role = "刺客",
        .hp = 880, .atk = 138, .def = 44, .speed = 116,
        .skill = {
            .name = "飞檐走壁",
            .desc = "对单体造成 190% 攻击伤害。",
            .type = SKILL_SINGLE, .mult = 1.9
        }
    },
    {
        .name = "白胜", .title = "白日鼠", .rarity = RARITY_RARE, .role = "辅助",
        .hp = 930, .atk = 122, .def = 48, .speed = 100,
        .skill = {
            .name = "蒙汗药酒",
            .desc = "对单体造成 160% 攻击伤害，30% 概率眩晕。",
            .type = SKILL_SINGLE, .mult = 1.6, .stun = 0.3
        }
    },
    {
        .name = "王英", .title = "矮脚虎", .rarity = RARITY_RARE, .role = "战士",
        .hp = 1020, .atk = 130, .def = 58, .speed = 88,
        .skill = {
            .name = "虎啸斩",
            .desc = "对单体造成 180% 攻击伤害。",
            .type = SKILL_SINGLE, .mult = 1.8
        }
    },
    {
        .name = "阮小二", .title = "立地太岁", .rarity = RARITY_RARE, .role = "战士",
        .hp = 1060, .atk = 126, .def = 60, .speed = 84,
        .skill = {
            .name = "水中蛟",
            .desc = "对单体造成 185% 攻击伤害。",
            .type = SKILL_SINGLE, .mult = 1.85
        }
    }
};

static const EnemyDef ENEMIES[ENEMY_COUNT] = {
    {"山贼", 250, 40, 12, 80, 0},
    {"官军", 300, 46, 20, 82, 0},
    {"高俅亲兵", 340, 52, 24, 86, 0},
    {"方腊军", 390, 60, 28, 90, 0},
    {"高俅", 1100, 88, 40, 92, 1},
    {"童贯", 1500, 105, 55, 86, 1},
    {"方腊", 1900, 130, 62, 98, 1}
};

static const FormationDef FORMATIONS[FORMATION_COUNT] = {
    {
        "雁行阵", "均衡推进：全体攻击 +6%、防御 +4%",
        {POS_FRONT, POS_FRONT, POS_BACK, POS_BACK, POS_BACK},
        .atk_bonus = 0.06, .def_bonus = 0.04
    },
    {
        "锋矢阵", "集中突击：全体攻击 +15%、速度 +6%，防御 -8%",
        {POS_FRONT, POS_CENTER, POS_CENTER, POS_BACK, POS_BACK},
        .atk_bonus = 0.15, .def_bonus = -0.08, .speed_bonus = 0.06
    },
    {
        "鱼鳞阵", "层层防守：全体生命 +14%、防御 +18%、闪避 +6%，攻击 -4%",
        {POS_FRONT, POS_FRONT, POS_FRONT, POS_BACK, POS_BACK},
        .atk_bonus = -0.04, .def_bonus = 0.18, .hp_bonus = 0.14, .dodge_bonus = 0.06
    },
    {
        "鹤翼阵", "两翼舒展：全体速度 +14%、闪避 +10%",
        {POS_FRONT, POS_CENTER, POS_BACK, POS_BACK, POS_FRONT},
        .speed_bonus = 0.14, .dodge_bonus = 0.10
    },
    {
        "锥形阵", "尖端突破：前排攻击 +32%，后排攻击 +8%",
        {POS_FRONT, POS_CENTER, POS_BACK, POS_BACK, POS_BACK},
        .atk_bonus = 0.04, .front_atk_bonus = 0.32, .back_atk_bonus = 0.08
    }
};

/* ============================ 全局状态 ============================ */

static GameState g;
static char g_logs[LOG_COUNT][200];
static int g_log_count = 0;
static int g_input_eof = 0;

/* ============================ 基础工具 ============================ */

static double rand01(void) {
    return (double)rand() / (double)RAND_MAX;
}

static int random_index(int n) {
    int value;
    if (n <= 0) {
        return 0;
    }
    value = (int)(rand01() * n);
    if (value < 0) {
        value = 0;
    }
    if (value >= n) {
        value = n - 1;
    }
    return value;
}

static int round_i(double value) {
    return (int)(value >= 0.0 ? value + 0.5 : value - 0.5);
}

static void add_log(const char *fmt, ...) {
    char buffer[200];
    va_list args;
    int limit;
    int i;

    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    limit = (g_log_count < LOG_COUNT) ? g_log_count : LOG_COUNT - 1;
    for (i = limit; i > 0; --i) {
        strcpy(g_logs[i], g_logs[i - 1]);
    }
    strncpy(g_logs[0], buffer, sizeof(g_logs[0]) - 1);
    g_logs[0][sizeof(g_logs[0]) - 1] = '\0';
    if (g_log_count < LOG_COUNT) {
        g_log_count++;
    }
}

static void make_stars(int star, char *out, size_t out_size) {
    size_t used = 0;
    int i;

    if (out_size == 0) {
        return;
    }
    out[0] = '\0';
    for (i = 0; i < 5; ++i) {
        const char *glyph = (i < star) ? "★" : "☆";
        size_t len = strlen(glyph);
        if (used + len + 1 > out_size) {
            break;
        }
        memcpy(out + used, glyph, len);
        used += len;
        out[used] = '\0';
    }
}

/* 读取一个整数；遇到 EOF 时设置 g_input_eof。 */
static int read_int(const char *prompt) {
    char line[128];

    printf("%s", prompt);
    fflush(stdout);
    while (fgets(line, sizeof(line), stdin) != NULL) {
        char *end = NULL;
        long value = strtol(line, &end, 10);
        if (end != line) {
            while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') {
                ++end;
            }
            if (*end == '\0') {
                return (int)value;
            }
        }
        printf("输入无效，请输入数字：");
        fflush(stdout);
    }
    g_input_eof = 1;
    return -1;
}

static int idle_rate(void) {
    return (int)(4.0 + (double)g.max_stage * 1.4);
}

static long long pending_idle_gold(void) {
    long long seconds;

    if (g.last_idle == 0) {
        return 0;
    }
    {
        double diff = difftime(time(NULL), g.last_idle);
        if (diff <= 0.0) {
            seconds = 0;
        } else {
            seconds = (long long)diff;
        }
    }
    if (seconds > 4LL * 3600LL) {
        seconds = 4LL * 3600LL;
    }
    return seconds * (long long)idle_rate();
}

static long long claim_idle(int show) {
    long long gain = pending_idle_gold();
    g.last_idle = time(NULL);
    if (gain > 0) {
        g.gold += gain;
        if (show) {
            printf(" 已领取放置收益：金币 +%lld。\n", gain);
        }
    }
    return gain;
}

/* ============================ 新游戏 / 存档 ============================ */

static void init_new_game(void) {
    memset(&g, 0, sizeof(g));
    g.gold = 1500;
    g.yuanbao = 400;
    g.tokens = 12;
    g.stage = 1;
    g.max_stage = 1;
    g.formation = 0;
    g.auto_next = 1;
    g.last_idle = time(NULL);
    g.draws = 0;
    g.wins = 0;

    {
        int i;
        for (i = 0; i < HERO_COUNT; ++i) {
            g.owned[i] = 0;
            g.level[i] = 1;
            g.star[i] = 0;
            g.shards[i] = 0;
        }
        for (i = 0; i < LINEUP_SIZE; ++i) {
            g.lineup[i] = -1;
        }
    }

    g.owned[H_WUSONG] = 1;
    g.owned[H_SONGJIANG] = 1;
    g.owned[H_HUARONG] = 1;
    g.owned[H_SUNERNIANG] = 1;
    g.owned[H_BAISHENG] = 1;

    g.lineup[0] = H_WUSONG;
    g.lineup[1] = H_SONGJIANG;
    g.lineup[2] = H_HUARONG;
    g.lineup[3] = H_SUNERNIANG;
    g.lineup[4] = H_BAISHENG;

    g_log_count = 0;
    add_log("欢迎来到梁山泊，招揽好汉，开始征战！");
}

static int save_game(void) {
    FILE *fp = fopen(SAVE_FILE, "w");
    int i;

    if (fp == NULL) {
        return 0;
    }

    fprintf(fp, "SHUIHU_SAVE 1\n");
    fprintf(fp, "%lld %lld %lld %d %d %d %d %lld %lld %lld\n",
            g.gold, g.yuanbao, g.tokens,
            g.stage, g.max_stage, g.formation, g.auto_next,
            (long long)g.last_idle, g.draws, g.wins);

    for (i = 0; i < HERO_COUNT; ++i) {
        fprintf(fp, "%d %d %d %lld\n",
                g.owned[i], g.level[i], g.star[i], g.shards[i]);
    }
    for (i = 0; i < LINEUP_SIZE; ++i) {
        fprintf(fp, "%d%c", g.lineup[i], (i == LINEUP_SIZE - 1) ? '\n' : ' ');
    }
    fclose(fp);
    return 1;
}

/* 返回 1：读取成功；0：文件不存在；-1：文件损坏。 */
static int load_game(void) {
    FILE *fp = fopen(SAVE_FILE, "r");
    GameState loaded;
    char magic[32];
    int version;
    int i;
    long long last_idle = 0;

    if (fp == NULL) {
        return 0;
    }

    if (fscanf(fp, "%31s %d", magic, &version) != 2 ||
        strcmp(magic, "SHUIHU_SAVE") != 0 || version != 1) {
        fclose(fp);
        return -1;
    }

    memset(&loaded, 0, sizeof(loaded));
    if (fscanf(fp, "%lld %lld %lld %d %d %d %d %lld %lld %lld",
               &loaded.gold, &loaded.yuanbao, &loaded.tokens,
               &loaded.stage, &loaded.max_stage, &loaded.formation,
               &loaded.auto_next, &last_idle, &loaded.draws, &loaded.wins) != 10) {
        fclose(fp);
        return -1;
    }

    if (loaded.gold < 0 || loaded.yuanbao < 0 || loaded.tokens < 0 ||
        loaded.stage < 1 || loaded.max_stage < 1 ||
        loaded.formation < 0 || loaded.formation >= FORMATION_COUNT ||
        (loaded.auto_next != 0 && loaded.auto_next != 1) ||
        last_idle < 0 || loaded.draws < 0 || loaded.wins < 0) {
        fclose(fp);
        return -1;
    }

    for (i = 0; i < HERO_COUNT; ++i) {
        int owned;
        int level;
        int star;
        long long shards;
        if (fscanf(fp, "%d %d %d %lld", &owned, &level, &star, &shards) != 4) {
            fclose(fp);
            return -1;
        }
        if (owned < 0 || owned > 1 || level < 1 || level > 1000 ||
            star < 0 || star > 5 || shards < 0) {
            fclose(fp);
            return -1;
        }
        loaded.owned[i] = owned;
        loaded.level[i] = level;
        loaded.star[i] = star;
        loaded.shards[i] = shards;
    }

    for (i = 0; i < LINEUP_SIZE; ++i) {
        if (fscanf(fp, "%d", &loaded.lineup[i]) != 1) {
            fclose(fp);
            return -1;
        }
        if (loaded.lineup[i] < -1 || loaded.lineup[i] >= HERO_COUNT) {
            fclose(fp);
            return -1;
        }
        if (loaded.lineup[i] >= 0 && !loaded.owned[loaded.lineup[i]]) {
            fclose(fp);
            return -1;
        }
    }

    for (i = 0; i < LINEUP_SIZE; ++i) {
        int j;
        if (loaded.lineup[i] < 0) {
            continue;
        }
        for (j = i + 1; j < LINEUP_SIZE; ++j) {
            if (loaded.lineup[i] == loaded.lineup[j]) {
                fclose(fp);
                return -1;
            }
        }
    }

    loaded.last_idle = (time_t)last_idle;
    fclose(fp);
    g = loaded;
    return 1;
}

/* ============================ 数值计算 ============================ */

static void hero_stats(int hero, int *hp, int *atk, int *def, int *speed) {
    const HeroDef *definition = &HEROES[hero];
    double growth = pow(1.035, (double)(g.max_stage > 1 ? g.max_stage - 1 : 0));
    double k = (1.0 + (double)(g.level[hero] - 1) * 0.085 +
                (double)g.star[hero] * 0.18) * growth;

    *hp = round_i((double)definition->hp * k);
    *atk = round_i((double)definition->atk * k);
    *def = round_i((double)definition->def * k);
    *speed = definition->speed + g.star[hero] * 2;
}

static void position_stats(int hero, int position, Stats *out) {
    const FormationDef *formation = &FORMATIONS[g.formation];
    int hp;
    int atk;
    int def;
    int speed;
    double atk_k;
    double hp_k;
    double def_k;
    double speed_k;

    hero_stats(hero, &hp, &atk, &def, &speed);

    atk_k = 1.0 + formation->atk_bonus;
    if (position == POS_FRONT) {
        atk_k += formation->front_atk_bonus;
    } else if (position == POS_BACK) {
        atk_k += formation->back_atk_bonus;
    } else {
        atk_k += 0.02;
    }
    if (position == POS_BACK) {
        atk_k += 0.05;
    }

    hp_k = 1.0 + formation->hp_bonus + (position == POS_FRONT ? 0.07 : 0.0);
    def_k = 1.0 + formation->def_bonus +
            (position == POS_FRONT ? 0.12 : (position == POS_CENTER ? 0.04 : 0.0));
    if (def_k < 0.2) {
        def_k = 0.2;
    }
    speed_k = 1.0 + formation->speed_bonus + (position == POS_BACK ? 0.03 : 0.0);

    out->hp = round_i((double)hp * hp_k);
    out->atk = round_i((double)atk * atk_k);
    out->def = round_i((double)def * def_k);
    out->speed = round_i((double)speed * speed_k);
    out->dodge = formation->dodge_bonus;
}

static long long team_power(void) {
    const FormationDef *formation = &FORMATIONS[g.formation];
    long long total = 0;
    int i;

    for (i = 0; i < LINEUP_SIZE; ++i) {
        int hero = g.lineup[i];
        Stats stats;
        if (hero < 0 || !g.owned[hero]) {
            continue;
        }
        position_stats(hero, formation->slots[i], &stats);
        total += round_i((double)stats.hp / 6.0 + (double)stats.atk * 2.6 +
                         (double)stats.def * 2.5 + stats.dodge * 40.0);
    }
    return total;
}

static int has_lineup(void) {
    int i;
    for (i = 0; i < LINEUP_SIZE; ++i) {
        if (g.lineup[i] >= 0 && g.owned[g.lineup[i]]) {
            return 1;
        }
    }
    return 0;
}

/* ============================ 战斗 ============================ */

static int alive_count(const Unit *units, int count) {
    int i;
    int alive = 0;
    for (i = 0; i < count; ++i) {
        if (units[i].alive) {
            alive++;
        }
    }
    return alive;
}

static int make_allies(Unit *out) {
    const FormationDef *formation = &FORMATIONS[g.formation];
    int count = 0;
    int i;

    for (i = 0; i < LINEUP_SIZE; ++i) {
        int hero = g.lineup[i];
        Stats stats;
        Unit *unit;
        if (hero < 0 || !g.owned[hero]) {
            continue;
        }

        position_stats(hero, formation->slots[i], &stats);
        unit = &out[count++];
        unit->side = 0;
        unit->pos = formation->slots[i];
        unit->hp = stats.hp;
        unit->max_hp = stats.hp;
        unit->atk = stats.atk;
        unit->def = stats.def;
        unit->speed = stats.speed;
        unit->energy = 50;
        unit->stun = 0;
        unit->buff = 0.0;
        unit->debuff = 0.0;
        unit->dodge = stats.dodge;
        unit->speed_buff = 0;
        unit->alive = 1;
        unit->skill = &HEROES[hero].skill;
        unit->name = HEROES[hero].name;
    }
    return count;
}

static int make_enemies(int stage, Unit *out) {
    const EnemyDef *types[MAX_UNITS];
    int type_count = 0;
    int i;
    int s = stage - 1;
    double scale;

    if (stage % 5 == 0) {
        int boss;
        int minion;
        int minion_count;

        if (stage < 10) {
            boss = E_BOSS_GAO;
        } else if (stage < 25) {
            boss = E_BOSS_TONG;
        } else {
            boss = E_BOSS_FANG;
        }
        if (stage < 10) {
            minion = E_BANDIT;
        } else if (stage < 25) {
            minion = E_SOLDIER;
        } else {
            minion = E_FANGLA;
        }
        minion_count = (stage < 10) ? 2 : 3;

        types[type_count++] = &ENEMIES[boss];
        for (i = 0; i < minion_count; ++i) {
            types[type_count++] = &ENEMIES[minion];
        }
    } else {
        int pool[3];
        int pool_size;
        if (stage < 5) {
            pool[0] = E_BANDIT;
            pool[1] = E_BANDIT;
            pool[2] = E_SOLDIER;
        } else if (stage < 15) {
            pool[0] = E_SOLDIER;
            pool[1] = E_SOLDIER;
            pool[2] = E_GUARD;
        } else {
            pool[0] = E_GUARD;
            pool[1] = E_FANGLA;
            pool[2] = E_FANGLA;
        }
        pool_size = 3;
        for (i = 0; i < MAX_UNITS; ++i) {
            int pick = pool[random_index(pool_size)];
            types[type_count++] = &ENEMIES[pick];
        }
    }

    if (s <= 29) {
        scale = pow(1.085, (double)s);
    } else {
        scale = pow(1.085, 29.0) * pow(1.035, (double)(s - 29));
    }

    for (i = 0; i < type_count; ++i) {
        const EnemyDef *definition = types[i];
        Unit *unit = &out[i];
        int speed_bonus = (stage < 20) ? stage : 20;

        unit->side = 1;
        if (definition->boss || i < 2) {
            unit->pos = POS_FRONT;
        } else if (i == 2) {
            unit->pos = POS_CENTER;
        } else {
            unit->pos = POS_BACK;
        }
        unit->max_hp = round_i((double)definition->hp * scale);
        unit->hp = unit->max_hp;
        unit->atk = round_i((double)definition->atk * scale);
        unit->def = round_i((double)definition->def * scale);
        unit->speed = definition->speed + speed_bonus;
        unit->energy = 30;
        unit->stun = 0;
        unit->buff = 0.0;
        unit->debuff = 0.0;
        unit->dodge = 0.0;
        unit->speed_buff = 0;
        unit->alive = 1;
        unit->skill = &ENEMY_SKILL;
        unit->name = definition->name;
    }

    return type_count;
}

static Unit *pick_target(Unit *units, int count, int lowest) {
    Unit *living[MAX_UNITS];
    int living_count = 0;
    int i;

    for (i = 0; i < count; ++i) {
        if (units[i].alive) {
            living[living_count++] = &units[i];
        }
    }
    if (living_count == 0) {
        return NULL;
    }

    if (lowest) {
        Unit *best = living[0];
        for (i = 1; i < living_count; ++i) {
            double candidate_ratio = (double)living[i]->hp / (double)living[i]->max_hp;
            double best_ratio = (double)best->hp / (double)best->max_hp;
            if (candidate_ratio < best_ratio) {
                best = living[i];
            }
        }
        return best;
    }

    {
        int weights[MAX_UNITS];
        int total = 0;
        int roll;
        for (i = 0; i < living_count; ++i) {
            int weight = TARGET_WEIGHTS[living[i]->pos];
            weights[i] = weight;
            total += weight;
        }
        roll = random_index(total);
        for (i = 0; i < living_count; ++i) {
            if (roll < weights[i]) {
                return living[i];
            }
            roll -= weights[i];
        }
    }
    return living[living_count - 1];
}

static int deal_damage(Unit *from, Unit *to, double mult, double pierce, int verbose) {
    double defense_factor = (pierce > 0.0) ? pierce : 1.0;
    double atk_buff = (from->buff > 0.0) ? (1.0 + from->buff) : 1.0;
    double atk_debuff = (from->debuff > 0.0) ? (1.0 - from->debuff) : 1.0;
    int crit;
    double base;
    double roll;
    int damage;

    if (!to->alive) {
        return 0;
    }

    if (to->dodge > 0.0 && rand01() < to->dodge) {
        if (verbose) {
            printf("  【%s】攻击【%s】，被闪避了。\n", from->name, to->name);
        }
        return 0;
    }

    crit = (rand01() < 0.12);
    base = (double)from->atk * atk_buff * atk_debuff * mult -
           (double)to->def * defense_factor * 0.45;
    if (base < 2.0) {
        base = 2.0;
    }
    roll = 0.9 + rand01() * 0.2;
    base *= roll;
    if (crit) {
        base *= 1.6;
    }
    damage = round_i(base);
    if (damage < 2) {
        damage = 2;
    }

    to->hp -= damage;
    if (to->hp < 0) {
        to->hp = 0;
    }
    if (to->hp == 0) {
        to->alive = 0;
    }

    if (verbose) {
        printf("  【%s】对【%s】造成 %d 点伤害%s（%s %d/%d）\n",
               from->name, to->name, damage, crit ? "，暴击" : "",
               to->name, to->hp, to->max_hp);
        if (!to->alive) {
            printf("  【%s】倒下了！\n", to->name);
        }
    }
    return damage;
}

static void apply_lifesteal(Unit *unit, int damage, double ratio, int verbose) {
    int heal;

    if (ratio <= 0.0 || damage <= 0) {
        return;
    }
    heal = round_i((double)damage * ratio);
    if (heal <= 0) {
        return;
    }
    unit->hp += heal;
    if (unit->hp > unit->max_hp) {
        unit->hp = unit->max_hp;
    }
    if (verbose) {
        printf("  【%s】吸取 %d 点生命（%d/%d）。\n",
               unit->name, heal, unit->hp, unit->max_hp);
    }
}

static void try_stun(Unit *target, const Skill *skill, int verbose) {
    if (target->alive && skill->stun > 0.0 && rand01() < skill->stun) {
        target->stun = 1;
        if (verbose) {
            printf("  【%s】被眩晕，将跳过下一次行动。\n", target->name);
        }
    }
}

static void do_skill(Unit *actor, Unit *allies, int ally_count,
                     Unit *foes, int foe_count, int verbose) {
    const Skill *skill = actor->skill;
    Unit *own;
    Unit *opponents;
    int own_count;
    int opponent_count;
    int i;

    if (skill == NULL) {
        return;
    }

    if (actor->side == 0) {
        own = allies;
        own_count = ally_count;
        opponents = foes;
        opponent_count = foe_count;
    } else {
        own = foes;
        own_count = foe_count;
        opponents = allies;
        opponent_count = ally_count;
    }

    if (verbose) {
        printf("\n  【%s】施展「%s」！\n", actor->name, skill->name);
    }

    if (skill->type == SKILL_HEAL_ALL) {
        int heal = round_i((double)actor->atk * skill->mult *
                           (actor->buff > 0.0 ? 1.0 + actor->buff : 1.0));
        for (i = 0; i < own_count; ++i) {
            if (!own[i].alive) {
                continue;
            }
            own[i].hp += heal;
            if (own[i].hp > own[i].max_hp) {
                own[i].hp = own[i].max_hp;
            }
            if (verbose) {
                printf("  【%s】恢复 %d 点生命（%d/%d）。\n",
                       own[i].name, heal, own[i].hp, own[i].max_hp);
            }
        }
        if (skill->buff > 0.0) {
            for (i = 0; i < own_count; ++i) {
                if (own[i].alive) {
                    own[i].buff = skill->buff;
                }
            }
            if (verbose) {
                printf("  全体队友攻击提升 %d%%。\n", round_i(skill->buff * 100.0));
            }
        }
        if (skill->speed_buff > 0) {
            for (i = 0; i < own_count; ++i) {
                if (own[i].alive) {
                    own[i].speed_buff = skill->speed_buff;
                }
            }
            if (verbose) {
                printf("  全体队友速度提升 %d。\n", skill->speed_buff);
            }
        }
        return;
    }

    if (skill->type == SKILL_ALL) {
        for (i = 0; i < opponent_count; ++i) {
            int damage;
            if (!opponents[i].alive) {
                continue;
            }
            damage = deal_damage(actor, &opponents[i], skill->mult, 0.0, verbose);
            apply_lifesteal(actor, damage, skill->lifesteal, verbose);
            try_stun(&opponents[i], skill, verbose);
            if (skill->debuff > 0.0 && opponents[i].alive) {
                opponents[i].debuff = skill->debuff;
            }
        }
        if (verbose && skill->debuff > 0.0) {
            printf("  敌方全体攻击降低 %d%%。\n", round_i(skill->debuff * 100.0));
        }
        return;
    }

    if (skill->type == SKILL_MULTI || skill->type == SKILL_LOWEST_MULTI) {
        int hit;
        for (hit = 0; hit < skill->hits; ++hit) {
            Unit *target = pick_target(opponents, opponent_count,
                                       skill->type == SKILL_LOWEST_MULTI);
            int damage;
            if (target == NULL) {
                break;
            }
            damage = deal_damage(actor, target, skill->mult, 0.0, verbose);
            apply_lifesteal(actor, damage, skill->lifesteal, verbose);
            try_stun(target, skill, verbose);
            if (skill->debuff > 0.0 && target->alive) {
                target->debuff = skill->debuff;
            }
        }
        return;
    }

    {
        Unit *target = pick_target(opponents, opponent_count,
                                   skill->type == SKILL_LOWEST);
        int damage;
        if (target == NULL) {
            return;
        }
        damage = deal_damage(actor, target, skill->mult, skill->pierce, verbose);
        apply_lifesteal(actor, damage, skill->lifesteal, verbose);
        try_stun(target, skill, verbose);
        if (skill->debuff > 0.0 && target->alive) {
            target->debuff = skill->debuff;
        }
    }
}

static int fight_stage(int verbose) {
    Unit allies[MAX_UNITS];
    Unit foes[MAX_UNITS];
    int ally_count;
    int foe_count;
    int stage = g.stage;
    int rounds = 0;
    int win;
    int first_clear;

    ally_count = make_allies(allies);
    if (ally_count == 0) {
        printf(" 请先安排至少一位好汉出战。\n");
        return 0;
    }
    foe_count = make_enemies(stage, foes);

    if (verbose) {
        int i;
        printf("\n============================================================\n");
        printf(" 第 %d 关 · %s\n", stage, (stage % 5 == 0) ? "重兵把守" : "替天行道");
        printf(" 我方：");
        for (i = 0; i < ally_count; ++i) {
            printf("%s%s", allies[i].name, (i + 1 == ally_count) ? "" : "、");
        }
        printf("\n 敌方：");
        for (i = 0; i < foe_count; ++i) {
            printf("%s%s", foes[i].name, (i + 1 == foe_count) ? "" : "、");
        }
        printf("\n============================================================\n");
    }

    while (rounds < 80) {
        Unit *order[MAX_UNITS * 2];
        int order_count = 0;
        int i;
        int j;

        rounds++;

        for (i = 0; i < ally_count; ++i) {
            if (allies[i].alive && allies[i].speed_buff > 0) {
                allies[i].speed += allies[i].speed_buff;
                allies[i].speed_buff = 0;
            }
        }
        for (i = 0; i < foe_count; ++i) {
            if (foes[i].alive && foes[i].speed_buff > 0) {
                foes[i].speed += foes[i].speed_buff;
                foes[i].speed_buff = 0;
            }
        }

        for (i = 0; i < ally_count; ++i) {
            if (allies[i].alive) {
                order[order_count++] = &allies[i];
            }
        }
        for (i = 0; i < foe_count; ++i) {
            if (foes[i].alive) {
                order[order_count++] = &foes[i];
            }
        }

        /* 稳定插入排序，按速度从高到低；同速时我方优先。 */
        for (i = 1; i < order_count; ++i) {
            Unit *key = order[i];
            j = i - 1;
            while (j >= 0 && order[j]->speed < key->speed) {
                order[j + 1] = order[j];
                --j;
            }
            order[j + 1] = key;
        }

        if (verbose) {
            printf("\n—— 第 %d 回合 ——\n", rounds);
        }

        for (i = 0; i < order_count; ++i) {
            Unit *actor = order[i];
            Unit *opponents;
            int opponent_count;

            if (!actor->alive) {
                continue;
            }
            if (alive_count(allies, ally_count) == 0 ||
                alive_count(foes, foe_count) == 0) {
                break;
            }

            if (actor->stun > 0) {
                actor->stun--;
                if (verbose) {
                    printf("  【%s】眩晕中，无法行动。\n", actor->name);
                }
                continue;
            }

            if (actor->side == 0) {
                opponents = foes;
                opponent_count = foe_count;
            } else {
                opponents = allies;
                opponent_count = ally_count;
            }

            if (actor->energy >= 100) {
                actor->energy = 0;
                do_skill(actor, allies, ally_count, foes, foe_count, verbose);
            } else {
                Unit *target;
                actor->energy += 30;
                if (actor->energy > 100) {
                    actor->energy = 100;
                }
                target = pick_target(opponents, opponent_count, 0);
                if (target != NULL) {
                    deal_damage(actor, target, 1.0, 0.0, verbose);
                }
            }

            /* 与网页版一致：增益/减益在各自行动结束后失效。 */
            actor->buff = 0.0;
            actor->debuff = 0.0;
        }

        if (alive_count(allies, ally_count) == 0 ||
            alive_count(foes, foe_count) == 0) {
            break;
        }
    }

    win = (alive_count(foes, foe_count) == 0 && alive_count(allies, ally_count) > 0);
    first_clear = (stage > g.max_stage);

    if (win) {
        long long gold = 70 + (long long)stage * 38 +
                         ((stage % 5 == 0) ? 200 : 0);
        int tokens = (stage % 3 == 0) ? 2 : ((stage % 5 == 0) ? 5 : 0);
        int yuanbao = (stage % 5 == 0) ? 60 : 6;

        g.gold += gold;
        g.tokens += tokens;
        g.yuanbao += yuanbao;
        g.wins++;
        if (stage > g.max_stage) {
            g.max_stage = stage;
        }
        g.stage = stage + 1;

        add_log("攻克第 %d 关，获得 %lld 金币。", stage, gold);

        if (verbose) {
            printf("\n------------------------------------------------------------\n");
            printf(" 大获全胜！历时 %d 回合，第 %d 关攻克。\n", rounds, stage);
            printf(" 奖励：金币 +%lld，元宝 +%d，招贤令 +%d%s\n",
                   gold, yuanbao, tokens, first_clear ? "（新纪录！）" : "");
        } else {
            printf(" 第 %d 关%s 胜利（%d 回合）｜金币 +%lld，元宝 +%d，招贤令 +%d%s\n",
                   stage, (stage % 5 == 0) ? "[BOSS]" : "",
                   rounds, gold, yuanbao, tokens, first_clear ? "（新纪录）" : "");
        }
    } else {
        int auto_was_on = g.auto_next;
        if (g.auto_next) {
            g.auto_next = 0;
        }
        add_log("第 %d 关战败，回梁山整顿。", stage);

        if (verbose) {
            printf("\n------------------------------------------------------------\n");
            printf(" 暂且退避！第 %d 关久攻不下（%d 回合）。\n", stage, rounds);
            printf(" 提示：调整阵容、提升等级，或先领取放置收益后再战。\n");
            if (auto_was_on) {
                printf(" 自动跳关已关闭。\n");
            }
        } else {
            printf(" 第 %d 关%s 战败（%d 回合）—— 自动跳关已关闭，回梁山休整。\n",
                   stage, (stage % 5 == 0) ? "[BOSS]" : "", rounds);
        }
    }

    save_game();
    return win;
}

static void do_battle(void) {
    if (!has_lineup()) {
        printf(" 请先安排好汉出战。\n");
        return;
    }

    (void)claim_idle(0);

    if (g.auto_next) {
        int fought = 0;
        int last_win = 1;
        printf("\n 自动跳关已开启：从第 %d 关开始连续挑战（单次最多 50 场）。\n", g.stage);
        while (fought < 50) {
            last_win = fight_stage(0);
            fought++;
            if (!last_win) {
                break;
            }
        }
        if (last_win && fought == 50) {
            printf(" 已自动连战 50 场，先回梁山休整。\n");
        }
    } else {
        fight_stage(1);
    }
    save_game();
}

/* ============================ 主界面 ============================ */

static void print_resources_line(void) {
    printf(" 金币 %lld | 元宝 %lld | 招贤令 %lld\n",
           g.gold, g.yuanbao, g.tokens);
}

static void print_main_screen(void) {
    int i;

    printf("\n============================================================\n");
    printf(" 水浒咸鱼传 · 好汉放置对战（C 控制台版）\n");
    print_resources_line();
    printf(" 当前关卡：第 %d 关%s | 历史最高：第 %d 关\n",
           g.stage, (g.stage % 5 == 0) ? "（BOSS）" : "", g.max_stage);
    printf(" 阵型：%s | 队伍战力：%lld\n",
           FORMATIONS[g.formation].name, team_power());
    printf(" 自动跳关：%s\n", g.auto_next ? "开" : "关");
    printf("============================================================\n");

    printf(" 出战阵容：");
    if (!has_lineup()) {
        printf("（空）");
    } else {
        int printed = 0;
        for (i = 0; i < LINEUP_SIZE; ++i) {
            int hero = g.lineup[i];
            if (hero < 0 || !g.owned[hero]) {
                continue;
            }
            if (printed > 0) {
                printf("  ");
            }
            printf("%s(Lv.%d)", HEROES[hero].name, g.level[hero]);
            printed++;
        }
    }
    printf("\n");

    printf("\n【梁山快报】\n");
    if (g_log_count == 0) {
        printf(" · 暂无消息\n");
    } else {
        int shown = (g_log_count < 4) ? g_log_count : 4;
        for (i = 0; i < shown; ++i) {
            printf(" · %s\n", g_logs[i]);
        }
    }

    printf("\n【聚义厅】每秒 +%d 金币，当前可领取 %lld 金币（最多累积 4 小时）\n",
           idle_rate(), pending_idle_gold());
    printf("\n 1. 出征   2. 招贤   3. 好汉   4. 布阵\n");
    printf(" 5. 领取放置收益   6. 自动跳关（%s）   7. 梁山快报\n",
           g.auto_next ? "开" : "关");
    printf(" 8. 重置存档   0. 保存并退出\n");
    printf(" 提示：自动跳关开启时会连续自动挑战；关闭后可逐场观看战斗过程。\n");
}

static void show_all_logs(void) {
    int i;
    printf("\n============================================================\n");
    printf(" 梁山快报（全部 %d 条）\n", g_log_count);
    printf("============================================================\n");
    if (g_log_count == 0) {
        printf(" 暂无消息。\n");
    } else {
        for (i = 0; i < g_log_count; ++i) {
            printf(" · %s\n", g_logs[i]);
        }
    }
}

static void reset_game(void) {
    int confirm = read_int(" 确认重置存档？输入 1 确认，0 取消：");
    if (g_input_eof) {
        return;
    }
    if (confirm != 1) {
        printf(" 已取消重置。\n");
        return;
    }
    remove(SAVE_FILE);
    init_new_game();
    add_log("已重置存档。");
    save_game();
    printf(" 存档已重置。\n");
}

/* ============================ 招贤 ============================ */

static int random_hero_of_rarity(int rarity) {
    int pool[HERO_COUNT];
    int count = 0;
    int i;

    for (i = 0; i < HERO_COUNT; ++i) {
        if (HEROES[i].rarity == rarity) {
            pool[count++] = i;
        }
    }
    if (count == 0) {
        return -1;
    }
    return pool[random_index(count)];
}

static void draw_heroes(int count) {
    int results[10];
    int guarantee_used = 0;
    int i;
    int new_count = 0;

    if (g.tokens < count) {
        printf(" 招贤令不足，无法招贤。\n");
        return;
    }

    g.tokens -= count;
    g.draws += count;

    for (i = 0; i < count; ++i) {
        double roll = rand01();
        int rarity;
        if (roll < 0.04) {
            rarity = RARITY_LEGEND;
        } else if (roll < 0.20) {
            rarity = RARITY_EPIC;
        } else {
            rarity = RARITY_RARE;
        }
        results[i] = random_hero_of_rarity(rarity);
    }

    if (count == 10) {
        int has_special = 0;
        for (i = 0; i < 10; ++i) {
            if (results[i] >= 0 && HEROES[results[i]].rarity != RARITY_RARE) {
                has_special = 1;
                break;
            }
        }
        if (!has_special) {
            results[9] = random_hero_of_rarity(RARITY_EPIC);
            guarantee_used = 1;
        }
    }

    printf("\n============================================================\n");
    printf(" 招贤结果（消耗 %d 枚招贤令）\n", count);
    printf("============================================================\n");

    for (i = 0; i < count; ++i) {
        int hero = results[i];
        int is_new;
        if (hero < 0) {
            continue;
        }
        is_new = !g.owned[hero];
        if (is_new) {
            g.owned[hero] = 1;
            g.level[hero] = 1;
            g.star[hero] = 0;
            g.shards[hero] = 0;
            new_count++;
            printf("  [%s] %s —— 新好汉！\n",
                   RARITY_NAMES[HEROES[hero].rarity], HEROES[hero].name);
        } else {
            long long shard = RARITY_SHARDS[HEROES[hero].rarity];
            g.shards[hero] += shard;
            printf("  [%s] %s —— 英魂 +%lld\n",
                   RARITY_NAMES[HEROES[hero].rarity], HEROES[hero].name, shard);
        }
    }

    if (guarantee_used) {
        printf("  [保底] 十连必出史诗，本次触发保底！\n");
    }

    printf(" 本次共获得 %d 位新好汉，重复好汉已转化为英魂。\n", new_count);
    add_log("招贤 %d 次，获得 %d 位新好汉。", count, new_count);
    save_game();
}

static void do_recruit_menu(void) {
    while (!g_input_eof) {
        int choice;
        printf("\n============================================================\n");
        printf(" 招贤纳士\n");
        print_resources_line();
        printf(" 概率：传说 4%% | 史诗 16%% | 稀有 80%%\n");
        printf(" 招贤一次：1 枚招贤令；十连：10 枚招贤令（必出史诗或传说）\n");
        printf(" 累计招贤：%lld 次 | 已收录：", g.draws);
        {
            int owned_count = 0;
            int i;
            for (i = 0; i < HERO_COUNT; ++i) {
                if (g.owned[i]) {
                    owned_count++;
                }
            }
            printf("%d / %d 位好汉\n", owned_count, HERO_COUNT);
        }
        printf("============================================================\n");
        printf(" 1. 招贤一次（1 令）\n");
        printf(" 2. 招贤十次（10 令，必出史诗或传说）\n");
        printf(" 0. 返回梁山\n");

        choice = read_int("请选择：");
        if (g_input_eof) {
            return;
        }
        if (choice == 0) {
            return;
        }
        if (choice == 1) {
            draw_heroes(1);
        } else if (choice == 2) {
            draw_heroes(10);
        } else {
            printf(" 无效操作，请重新选择。\n");
        }
    }
}

/* ============================ 好汉 ============================ */

static void collect_owned_sorted(int *ids, int *count_out) {
    int count = 0;
    int i;

    for (i = 0; i < HERO_COUNT; ++i) {
        if (g.owned[i]) {
            ids[count++] = i;
        }
    }

    for (i = 1; i < count; ++i) {
        int key = ids[i];
        int j = i - 1;
        while (j >= 0) {
            int a = ids[j];
            int better = 0;
            if (HEROES[a].rarity < HEROES[key].rarity) {
                better = 1;
            } else if (HEROES[a].rarity == HEROES[key].rarity &&
                       g.level[a] < g.level[key]) {
                better = 1;
            }
            if (!better) {
                break;
            }
            ids[j + 1] = ids[j];
            --j;
        }
        ids[j + 1] = key;
    }
    *count_out = count;
}

static void print_hero_detail(int hero) {
    int hp;
    int atk;
    int def;
    int speed;
    char stars[32];
    int max_level = 20 + g.star[hero] * 20;
    long long level_cost = 50 + (long long)g.level[hero] * 35;
    long long star_need = (long long)(g.star[hero] + 1) * 20;
    long long star_cost = 500LL * (long long)(g.star[hero] + 1);

    hero_stats(hero, &hp, &atk, &def, &speed);
    make_stars(g.star[hero], stars, sizeof(stars));

    printf("\n============================================================\n");
    printf(" %s · %s\n", HEROES[hero].name, HEROES[hero].title);
    printf(" 品质：%s | 定位：%s | 等级：Lv.%d | 星级：%s\n",
           RARITY_NAMES[HEROES[hero].rarity], HEROES[hero].role,
           g.level[hero], stars);
    printf(" 生命：%d | 攻击：%d | 防御：%d | 速度：%d\n", hp, atk, def, speed);
    printf(" 技能「%s」：%s\n",
           HEROES[hero].skill.name, HEROES[hero].skill.desc);
    printf(" 英魂：%lld\n", g.shards[hero]);
    printf(" 升级：%s（消耗 %lld 金币，等级上限 Lv.%d）\n",
           (g.level[hero] >= max_level) ? "已满级" : "可升级",
           level_cost, max_level);
    if (g.star[hero] >= 5) {
        printf(" 升星：已满星\n");
    } else {
        printf(" 升星：需要 %lld 英魂 + %lld 金币（当前 %lld/%lld 英魂）\n",
               star_need, star_cost, g.shards[hero], star_need);
    }
    printf("============================================================\n");
}

static void hero_detail_menu(int hero) {
    while (!g_input_eof) {
        int choice;
        int hp;
        int atk;
        int def;
        int speed;

        print_hero_detail(hero);
        printf(" 1. 升级   2. 升星   0. 返回\n");
        choice = read_int("请选择：");
        if (g_input_eof) {
            return;
        }
        if (choice == 0) {
            return;
        }

        if (choice == 1) {
            int max_level = 20 + g.star[hero] * 20;
            long long cost = 50 + (long long)g.level[hero] * 35;
            if (g.level[hero] >= max_level) {
                printf(" 等级已达上限。\n");
                continue;
            }
            if (g.gold < cost) {
                printf(" 金币不足，升级需要 %lld 金币。\n", cost);
                continue;
            }
            g.gold -= cost;
            g.level[hero]++;
            hero_stats(hero, &hp, &atk, &def, &speed);
            printf(" 升级成功！%s 现在为 Lv.%d，生命 %d、攻击 %d、防御 %d。\n",
                   HEROES[hero].name, g.level[hero], hp, atk, def);
            save_game();
        } else if (choice == 2) {
            long long need = (long long)(g.star[hero] + 1) * 20;
            long long cost = 500LL * (long long)(g.star[hero] + 1);
            if (g.star[hero] >= 5) {
                printf(" 星级已达上限。\n");
                continue;
            }
            if (g.shards[hero] < need) {
                printf(" 英魂不足，升星需要 %lld 英魂。\n", need);
                continue;
            }
            if (g.gold < cost) {
                printf(" 金币不足，升星需要 %lld 金币。\n", cost);
                continue;
            }
            g.shards[hero] -= need;
            g.gold -= cost;
            g.star[hero]++;
            printf(" 升星成功！%s 现在为 %d 星。\n", HEROES[hero].name, g.star[hero]);
            save_game();
        } else {
            printf(" 无效操作，请重新选择。\n");
        }
    }
}

static void do_heroes_menu(void) {
    while (!g_input_eof) {
        int ids[HERO_COUNT];
        int count;
        int choice;
        int i;
        char stars[32];

        collect_owned_sorted(ids, &count);
        printf("\n============================================================\n");
        printf(" 我的好汉（%d / %d）\n", count, HERO_COUNT);
        print_resources_line();
        printf("============================================================\n");
        for (i = 0; i < count; ++i) {
            int hero = ids[i];
            make_stars(g.star[hero], stars, sizeof(stars));
            printf(" %2d. %s（%s·%s） Lv.%d %s 英魂 %lld\n",
                   i + 1, HEROES[hero].name,
                   RARITY_NAMES[HEROES[hero].rarity], HEROES[hero].role,
                   g.level[hero], stars, g.shards[hero]);
        }
        printf(" 0. 返回梁山\n");

        choice = read_int("选择好汉查看详情：");
        if (g_input_eof) {
            return;
        }
        if (choice == 0) {
            return;
        }
        if (choice < 1 || choice > count) {
            printf(" 无效编号，请重新选择。\n");
            continue;
        }
        hero_detail_menu(ids[choice - 1]);
    }
}

/* ============================ 布阵 ============================ */

static void print_lineup_screen(void) {
    int i;
    char stars[32];
    const FormationDef *formation = &FORMATIONS[g.formation];

    printf("\n============================================================\n");
    printf(" 排兵布阵\n");
    printf(" 当前阵型：%s — %s\n", formation->name, formation->desc);
    printf(" 队伍战力：%lld\n", team_power());
    printf("============================================================\n");

    for (i = 0; i < LINEUP_SIZE; ++i) {
        int hero = g.lineup[i];
        int position = formation->slots[i];
        printf(" [%d] %s  ", i + 1, POS_NAMES[position]);
        if (hero >= 0 && g.owned[hero]) {
            make_stars(g.star[hero], stars, sizeof(stars));
            printf("%s（%s·Lv.%d %s）\n",
                   HEROES[hero].name, HEROES[hero].role,
                   g.level[hero], stars);
        } else {
            printf("空位\n");
        }
    }

    printf("\n 1-5. 更换对应位置的好汉\n");
    printf(" 6. 更换阵型\n");
    printf(" 0. 返回梁山\n");
}

static void choose_hero_for_slot(int slot) {
    int ids[HERO_COUNT];
    int count;
    int i;
    int choice;
    char stars[32];

    collect_owned_sorted(ids, &count);
    printf("\n============================================================\n");
    printf(" 选择上阵好汉（%s）\n", POS_NAMES[FORMATIONS[g.formation].slots[slot]]);
    printf("============================================================\n");
    for (i = 0; i < count; ++i) {
        int hero = ids[i];
        int j;
        int current_slot = -1;
        for (j = 0; j < LINEUP_SIZE; ++j) {
            if (g.lineup[j] == hero) {
                current_slot = j;
                break;
            }
        }
        make_stars(g.star[hero], stars, sizeof(stars));
        printf(" %2d. %s（%s·Lv.%d %s）%s\n",
               i + 1, HEROES[hero].name, RARITY_NAMES[HEROES[hero].rarity],
               g.level[hero], stars,
               current_slot >= 0 ? " [已在阵容]" : "");
    }
    printf(" 0. 返回（不修改）   -1. 清空该位置\n");

    choice = read_int("选择好汉编号：");
    if (g_input_eof) {
        return;
    }
    if (choice == 0) {
        return;
    }
    if (choice == -1) {
        g.lineup[slot] = -1;
        printf(" 已清空 %d 号位置。\n", slot + 1);
        save_game();
        return;
    }
    if (choice < 1 || choice > count) {
        printf(" 无效编号。\n");
        return;
    }

    {
        int hero = ids[choice - 1];
        int old_slot = -1;
        for (i = 0; i < LINEUP_SIZE; ++i) {
            if (g.lineup[i] == hero) {
                old_slot = i;
                break;
            }
        }
        if (old_slot >= 0 && old_slot != slot) {
            g.lineup[old_slot] = g.lineup[slot];
        }
        g.lineup[slot] = hero;
        printf(" %s 已上阵到 %d 号位置。\n", HEROES[hero].name, slot + 1);
        save_game();
    }
}

static void choose_formation(void) {
    int choice;
    int i;

    printf("\n============================================================\n");
    printf(" 阵型选择\n");
    printf("============================================================\n");
    for (i = 0; i < FORMATION_COUNT; ++i) {
        printf(" %d. %s — %s\n", i + 1, FORMATIONS[i].name, FORMATIONS[i].desc);
    }
    printf(" 0. 返回\n");

    choice = read_int("选择阵型：");
    if (g_input_eof) {
        return;
    }
    if (choice == 0) {
        return;
    }
    if (choice < 1 || choice > FORMATION_COUNT) {
        printf(" 无效阵型。\n");
        return;
    }
    g.formation = choice - 1;
    printf(" 已切换至%s。\n", FORMATIONS[g.formation].name);
    save_game();
}

static void do_lineup_menu(void) {
    while (!g_input_eof) {
        int choice;
        print_lineup_screen();
        choice = read_int("请选择：");
        if (g_input_eof) {
            return;
        }
        if (choice == 0) {
            return;
        }
        if (choice >= 1 && choice <= LINEUP_SIZE) {
            choose_hero_for_slot(choice - 1);
        } else if (choice == 6) {
            choose_formation();
        } else {
            printf(" 无效操作，请重新选择。\n");
        }
    }
}

/* ============================ 入口 ============================ */

int main(void) {
    int load_result;

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    srand((unsigned)time(NULL));

    init_new_game();
    load_result = load_game();
    if (load_result == 1) {
        g_log_count = 0;
        add_log("已读取梁山存档，继续征战。");
    } else if (load_result < 0) {
        printf(" 检测到存档文件损坏，已开始新游戏。\n");
        g_log_count = 0;
        add_log("存档损坏，已重新开始。");
    }

    {
        long long offline = claim_idle(0);
        if (offline > 0) {
            add_log("离开期间，聚义厅产出 %lld 金币。", offline);
        }
        save_game();
    }

    printf("============================================================\n");
    printf(" 水浒咸鱼传 · 好汉放置对战（C 控制台版）\n");
    printf(" 欢迎来到梁山泊！输入菜单编号后按回车即可操作。\n");
    printf("============================================================\n");

    while (!g_input_eof) {
        int choice;
        print_main_screen();
        choice = read_int("请选择：");
        if (g_input_eof) {
            break;
        }

        switch (choice) {
        case 1:
            do_battle();
            break;
        case 2:
            do_recruit_menu();
            break;
        case 3:
            do_heroes_menu();
            break;
        case 4:
            do_lineup_menu();
            break;
        case 5: {
            long long gain = claim_idle(1);
            if (gain == 0) {
                printf(" 还没有累积到放置收益。\n");
            } else {
                add_log("领取聚义厅收益 %lld 金币。", gain);
            }
            save_game();
            break;
        }
        case 6:
            g.auto_next = !g.auto_next;
            printf(" 自动跳关已%s。\n", g.auto_next ? "开启" : "关闭");
            save_game();
            break;
        case 7:
            show_all_logs();
            break;
        case 8:
            reset_game();
            break;
        case 0:
            save_game();
            printf("\n 已保存，后会有期。\n");
            return 0;
        default:
            printf(" 无效操作，请重新选择。\n");
            break;
        }
    }

    save_game();
    printf("\n 已保存，后会有期。\n");
    return 0;
}
