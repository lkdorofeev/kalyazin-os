/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Break a block in reach and let the experience travel to the player.
 * The same loot roll must behave identically in both kinds of rock. */
static int ore_harvest_test(Game *g){
    static const struct { Kind shallow,deep;uint8_t xp; } seams[]={
        {COAL_ORE,889,1},{COPPER_ORE,890,0},{DIAMOND_ORE,891,1},
        {EMERALD_ORE,892,1},{GOLD_ORE,893,0},{IRON_ORE,894,0},
        {LAPIS_ORE,895,1},{REDSTONE_ORE,896,1},{REDSTONE_ORE+1,897,1},
        {STONE,880,0}
    };
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    controls_reset();g->menu=PLAY;memset(g->mobs,0,sizeof g->mobs);
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    g->player.slot=g->player.pitch=g->player.yaw=0;g->player.ground=1;
    for(unsigned i=0;i<sizeof seams/sizeof *seams;i++){
        Kind plain=seams[i].shallow;
        int common=0;
        for(int deep=0;deep<=1;deep++)for(int mode=0;mode<=3;mode++){
            Kind k=deep?seams[i].deep:plain;
            if(mode==3&&item[k].level<=item[PICK_WOOD].level)continue;
            memset(g->bag,0,sizeof g->bag);memset(g->flying,0,sizeof g->flying);
            *selected(g)=(Stack){.kind=mode==3?PICK_WOOD:PICK_DIAMOND,.n=1};
            if(mode==1)CHECK(add_charm(selected(g),EN_FORTUNE,3));
            if(mode==2)CHECK(add_charm(selected(g),EN_SILK_TOUCH,1));
            g->player.xp=0;g->rng=3; /* Fortune rolls its full three-item bonus. */
            CHECK(place(g->world,64,7,66,k)&&ray(g).kind==k&&edit(g,0));
            CHECK(!block(g->world,64,7,66)&&selected(g)->wear==1);
            for(int j=0;j<24;j++)flights(g);
            Stack out=g->bag[1];
            CHECK(g->player.xp==(mode<2?seams[i].xp:0));
            if(mode==3){CHECK(!out.kind);continue;}
            if(mode==2){
                CHECK(out.n==1&&out.kind==(plain==REDSTONE_ORE+1?k-1:k));
                continue;
            }
            CHECK(out.kind==item[plain==STONE?k:plain].drop);
            if(!mode&&!deep)common=out.n;
            CHECK(common>0&&out.n==common+(mode&&plain!=STONE?3:0));
            if(!mode&&(plain==REDSTONE_ORE||plain==REDSTONE_ORE+1))CHECK(out.n==5);
        }
    }
    puts("PASS stone and deepslate ore pairs, lit redstone, XP pickup, Fortune, Silk Touch and tool requirements");
    return 0;
}
