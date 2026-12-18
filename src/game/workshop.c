/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Native mcl_enchanting, mcl_anvils, mcl_smithing_table and mcl_grindstone.
 * A ghost slot refers to an item in the bag until the output is taken.
 * Reopening a table never rolls a new deal. Only a completed enchant does. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static int find_id(const Kind *list,int n,Kind k){
    for(int j=0;j<n;j++)if(list[j]==k)return j;
    return -1;
}
static int pattern(Kind k){return find_id(templates,TEMPLATE_COUNT,k);}
static int mineral(Kind k){return find_id(minerals,MINERAL_COUNT,k);}
Kind station_at(const Game *g){
    int index=g->station-1;
    return (unsigned)index<(unsigned)g->world->count?g->world->blocks[index]:AIR;
}
static int repairable(Kind k,Kind mat){
    int need=item[base_kind(k)].repair;
    return need<0?!!(item[mat].groups&(1u<<(-need-1))):need&&mat==need;
}
static int tool_item(Kind k){return k==BOOK_MAGIC||k==BOOK||item[k].uses;}
static Stack ingredient(const Game *g,int i){
    return (unsigned)i<BAG?g->bag[i]:(Stack){0};
}
/* A cut refers to one live stack. Only the output slot commits inventory.
 * The recipe index is sorted by source. These tables are cold during play. */
#include "cutting.inc"
int cut_list(Kind k,Stack *options){
    int first=0,end=(int)(sizeof cuts_by_input/sizeof *cuts_by_input)-1;
    while(first<end){
        int mid=(first+end)/2;
        if(cuts_by_input[mid].input<k)first=mid+1;else end=mid;
    }
    if(!k||cuts_by_input[first].input!=k)return 0;
    int start=cuts_by_input[first].start,n=cuts_by_input[first+1].start-start;
    if(n>STONE_OPTIONS)return 0;
    if(options)for(int j=0;j<n;j++){
        unsigned word=cut_outputs[start+j];
        options[j]=(Stack){.kind=word&0x3fff,.n=1u<<(word>>14)};
    }
    return n;
}
static void cut_input(Game *g,int slot){
    Stack source=ingredient(g,slot);
    if(slot>=0&&slot!=g->spell_slot){
        if(!valid_stack(source)||!cut_list(source.kind,NULL)){
            last_message(g,"Select stone, copper or another cuttable block");
            return;
        }
        g->spell_slot=slot;g->cut_from=source.kind;
        g->selected=2;
    }else{
        g->cut_from=AIR;g->spell_slot=-1;g->selected=1;
    }
    g->cut_into=AIR;g->message_until=0;
}
static int cut_product(const Game *g,Kind result,Stack *out){
    Stack source=ingredient(g,g->spell_slot),choices[STONE_OPTIONS];
    if(!result||source.kind!=g->cut_from||!valid_stack(source))return 0;
    int n=cut_list(source.kind,choices);
    for(int i=0;i<n;i++)if(choices[i].kind==result&&valid_stack(choices[i])){
        *out=choices[i];return 1;
    }
    return 0;
}
int cut_action(Game *g,int result,int bulk){
    if(g->menu!=FORGE||station_at(g)!=STONECUTTER||net_online())return 0;
    Stack out;
    if(result){
        if((unsigned)result>=ITEMS||!cut_product(g,result,&out))return 0;
        g->cut_into=result;g->message_until=0;
        if(!g->pointer)g->selected=0;
        return 1;
    }
    if(!cut_product(g,g->cut_into,&out)){
        last_message(g,"Choose a shape first");return 0;
    }
    int i=g->spell_slot,limit=stack_limit(out.kind);
    int count=bulk?(g->creative?limit/out.n:g->bag[i].n):1;
    /* A whole stack can fit when the final input releases its slot.
     * Otherwise offer only the complete batches the bag can take. */
    unsigned space=0;
    for(int j=0;j<BAG;j++){
        if(!g->bag[j].kind)space+=limit;
        else if(same_item(g->bag[j],out))space+=limit-g->bag[j].n;
    }
    unsigned extra=(!g->creative&&count==g->bag[i].n)?limit:0;
    if((unsigned)(count*out.n)>space+extra)count=space/out.n;
    if(!count){last_message(g,"Make room for the result");return 0;}
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);
    out.n*=count;
    if((!g->creative&&!take(&bag[i],count))||!add_stack(bag,BAG,out))return 0;
    memcpy(g->bag,bag,sizeof bag);
    if(bag[i].kind!=g->cut_from)cut_input(g,-1);
    g->auto_save=1;g->message_until=0;play_sfx(FX_CRAFT);
    return 1;
}
static void tag_begin(Game *g,int index){
    g->spell_slot=index;g->second=g->third=-1;
    g->inscription=(TagName){0};
    const char *s=name_text(g->world,g->bag[index].style);
    g->tag_caret=strlen(s);
    memcpy(g->inscription.text,s,g->tag_caret);
    g->tag_anchor=0;g->inscribe=1;g->selected=2;
}
static TagName cleaned_tag(const Game *g){
    const char *p=g->inscription.text;
    while(*p==' ')p++;
    size_t n=strlen(p);
    while(n&&p[n-1]==' ')n--;
    TagName label={0};
    memcpy(label.text,p,n);
    return label;
}
int open_station(Game *g,Aim a){
    Kind b=a.kind;
    int mode=b==BEACON?BEACON_MENU:b==LOOM?WEAVING:b==ENCHANT?ARCANA:(is_anvil(b)||b==SMITH||b==GRIND||b==CARTOGRAPHY_TABLE||b==STONECUTTER)?FORGE:brewing(b)?BREW:0;
    if(!mode||!a.valid||!within(g->world,a.x,a.y,a.z)||net_online())return 0;
    g->station=address(g->world,a.x,a.y,a.z)+1;
    if(station_at(g)!=b)return 0;
    if(mode==BEACON_MENU)return beacon_open(g);
    if(mode==WEAVING)return weave_open(g);
    if(b==STONECUTTER){
        g->spell_slot=g->second=g->third=-1;
        go_menu(g,mode);
        cut_input(g,cut_list(selected(g)->kind,NULL)?g->player.slot:-1);
        return 1;
    }
    if(b==CARTOGRAPHY_TABLE){
        g->spell_slot=g->second=g->third=-1;
        Kind k=selected(g)->kind;
        if(k==FILLED_MAP)g->spell_slot=g->player.slot;
        else if(k==MAP_PAPER||k==EMPTY_MAP||k==CLEAR_PANE)g->second=g->player.slot;
        go_menu(g,mode);
        g->selected=g->spell_slot>=0?2:1;
        return 1;
    }
    if(mode==BREW){
        g->active_store=store_at(g->world,g->station-1,1);
        if(g->active_store<0){last_message(g,"No space for a brewing stand");return 1;}
    }else{
        Kind k=selected(g)->kind;
        g->spell_slot=tool_item(k)||(is_anvil(b)&&k==NAMETAG)?g->player.slot:-1;
        g->second=g->third=-1;
        if(!g->extra.pack.table_seed)g->extra.pack.table_seed=random_u(g)|1;
    }
    go_menu(g,mode);
    if(is_anvil(b)&&selected(g)->kind==NAMETAG)tag_begin(g,g->player.slot);
    if(mode!=BREW&&g->spell_slot<0)g->selected=mode==ARCANA?3:1;
    return 1;
}
void station_select(Game *g,int i,int force){
    if(i==-4){
        if(is_anvil(station_at(g))&&ingredient(g,g->spell_slot).kind==NAMETAG){
            g->inscribe=1;g->selected=2;
        }
        return;
    }
    g->inscribe=0;
    if(station_at(g)==STONECUTTER){
        if(i==-1||(unsigned)i<BAG)cut_input(g,i);
        return;
    }
    if(i<0){
        if(i==-1)g->spell_slot=-1;
        if(i==-2)g->second=-1;
        if(i==-3)g->third=-1;
        return;
    }
    if((unsigned)i>=BAG)return;
    Kind k=g->bag[i].kind,b=station_at(g);
    if(!k)return;
    if(i==g->spell_slot){g->spell_slot=-1;return;}
    if(i==g->second){g->second=-1;return;}
    if(i==g->third){g->third=-1;return;}
    if(is_anvil(b)&&k==NAMETAG){
        tag_begin(g,i);play_sfx(FX_CLICK);return;
    }
    if(b==CARTOGRAPHY_TABLE){
        if(k==FILLED_MAP)g->spell_slot=i;
        else if(k==MAP_PAPER||k==EMPTY_MAP||k==CLEAR_PANE)g->second=i;
        else{last_message(g,"Use a map, paper or a clear glass pane");return;}
        play_sfx(FX_CLICK);
        return;
    }
    Kind current=ingredient(g,g->spell_slot).kind;
    if(is_anvil(b)&&current==NAMETAG){
        g->spell_slot=g->second=g->third=-1;current=AIR;
    }
    if(b==ENCHANT){
        if(k==LAPIS){last_message(g,"Lapis is taken from the bag");return;}
        g->spell_slot=i;
    }else if(b==SMITH){
        if(pattern(k)>=0||k==UPGRADE)g->third=i;
        else if(mineral(k)>=0)g->second=i;
        else g->spell_slot=i;
    }else if(force||(current&&(plain_kind(current)==plain_kind(k)||k==BOOK_MAGIC||repairable(current,k))))g->second=i;
    else if(tool_item(k))g->spell_slot=i;
    else g->second=i;
    play_sfx(FX_CLICK);
}
static int shelves(Game *g){
    Level *l=g->world;
    int x,y,z,n=0;
    if(!located(l,g->station-1,&x,&y,&z))return 0;
    for(int a=-2;a<=2;a++)for(int b=-2;b<=2;b++){
        if(abs(a)<2&&abs(b)<2)continue;
        for(int j=0;j<=1;j++){
            if(block(l,x+a,y+j,z+b)!=BOOKS||block(l,x+a/2,y+j,z+b/2))continue;
            if(++n==15)return 15;
        }
    }
    return n;
}
static unsigned deal_rand(uint32_t *seed,unsigned n){
    *seed=dice(*seed+0x9e3779b9u);
    return ((uint64_t)n * *seed)>>32;
}
/* Select only applicable spells whose supplied power window is open.
 * Using the weights over the legal subset avoids rerolling empty entries. */
static int roll(Stack *s,uint64_t *choices,int level,uint32_t *seed){
    uint8_t ranks[EN_COUNT]={0};
    unsigned total=0;
    for(int id=1;id<EN_COUNT;id++){
        const Spell *d=spells+id;
        if(!(*choices&effect_bit(id))||(d->flags&TREASURE))continue;
        for(int n=d->cap;n>0;n--){
            if(level<d->range[n-1][0]||level>d->range[n-1][1])continue;
            ranks[id]=n;total+=d->weight;break;
        }
    }
    if(!total)return 0;
    int r=deal_rand(seed,total);
    for(int id=1;id<EN_COUNT;id++)if(ranks[id]&&(r-=spells[id].weight)<0){
        *choices&=~(effect_bit(id)|spells[id].conflict);
        return add_charm(s,id,ranks[id]);
    }
    return 0;
}
void trial_enchant(Stack *s,int power,uint32_t *seed){
    uint64_t choices=ability(s->kind)->allowed;
    while(power>0&&roll(s,&choices,power,seed)){
        if((int)deal_rand(seed,50)>power)break;
        power/=2;
    }
}
static void enchant(Game *g,Work *w,Stack a,int row){
    w->shelves=shelves(g);
    if((unsigned)row>=3)return;
    if(!a.kind){w->hint="Choose a tool, book or armor";return;}
    const Ability *r=ability(a.kind);
    if(rune(a)||a.kind!=plain_kind(a.kind)){w->hint="Already enchanted";return;}
    if(!r->primary||!r->power){w->hint="Cannot enchant this here";return;}
    uint32_t seed=g->extra.pack.table_seed^dice(a.kind);
    int base=1+deal_rand(&seed,8)+w->shelves/2;
    base+=deal_rand(&seed,w->shelves+1);
    int level=!row?base/3:row==1?base*2/3+1:limit(base,w->shelves*2,30);
    w->lapis=w->levels=row+1;
    w->required=level=limit(level,row+1,30);
    seed=dice(seed^row);
    level+=1+deal_rand(&seed,1+r->power/4);
    level+=deal_rand(&seed,1+r->power/4);
    int jitter=(int)deal_rand(&seed,256)-255;
    jitter+=(int)deal_rand(&seed,256);
    level=limit((level*(1700+jitter)+850)/1700,1,100);
    Stack result=a;result.n=1;
    uint64_t choices=r->primary;
    while(level>0&&roll(&result,&choices,level,&seed)){
        if((int)deal_rand(&seed,50)>level)break;
        level/=2;
    }
    if(!rune(result)){w->hint="No compatible enchantment";return;}
    w->out=result;
    if(!g->creative&&xp_level(g->player.xp)<w->required)w->hint="More experience needed";
    else if(!g->creative&&possessions(g,LAPIS)<w->lapis)w->hint="More lapis needed";
}


static void smithing(Work *w,Stack a,Stack b,Stack c){
    if(!a.kind){w->hint="Choose equipment";return;}
    if(!c.kind){w->hint="Choose a smithing template";return;}
    if(!b.kind){w->hint="Choose a mineral";return;}
    if(c.kind==UPGRADE){
        Kind target=item[a.kind].upgrade;
        if(!target||!item[a.kind].uses){w->hint="Choose diamond gear";return;}
        if(b.kind!=NETHER_INGOT){w->hint="Needs netherite ingot";return;}
        if(rune(a))target=item[target].enchanted;
        if(!target||!item[target].uses){w->hint="No upgrade";return;}
        a.wear=(a.wear*item[target].uses)/item[a.kind].uses;
        a.kind=target;
    }else{
        int m=mineral(b.kind),t=pattern(c.kind);
        if(m<0||t<0||!item[a.kind].armor){w->hint="Armor, template and mineral";return;}
        int style=t*MINERAL_COUNT+m+1;
        if(a.style==style){w->hint="Already trimmed";return;}
        a.style=style;
    }
    w->out=a;w->n=1;
}
static void grind(Work *w,Stack a,Stack b){
    if(!tool_item(a.kind)||a.kind==BOOK){w->hint="Choose gear or a magic book";return;}
    Stack clean={.kind=plain_kind(a.kind),.n=1,.wear=a.wear,.style=a.style};
    if(b.kind){
        if(!item[a.kind].uses||plain_kind(a.kind)!=plain_kind(b.kind)){
            w->hint="Use another of the same kind";return;
        }
        int cap=item[a.kind].uses;
        clean.wear=limit(a.wear+b.wear-cap-cap/20,0,cap-1);w->n=1;
    }
    for(int i=0;i<2;i++){
        Stack s=i?b:a;
        for(int j=0;j<MAX_CHARMS&&s.ench[j];j++){
            Charm c=charms[s.ench[j]];
            if(spells[c.id].flags&CURSE)add_charm(&clean,c.id,c.level);
            else w->refund+=spells[c.id].range[c.level-1][0];
        }
    }
    if(!w->refund&&!b.kind){w->hint="No removable enchantments";return;}
    w->refund=(w->refund+1)/2;w->out=clean;
}
static void anvil(Game *g,Work *w,Stack a,Stack b){
    if(a.kind==NAMETAG){
        TagName label=cleaned_tag(g);
        if(!label.text[0]){w->hint="Enter a name";return;}
        const TravelItems *c=&g->world->personal;
        unsigned id=1;
        while(id<=c->name_count&&strcmp(c->names[id-1].text,label.text))id++;
        if(id==a.style){w->hint="Already named";return;}
        if(id>TAG_NAMES){w->hint="Use a previous name";return;}
        w->out=(Stack){.kind=NAMETAG,.n=1,.style=id};
        w->levels=w->required=1;
        if(!g->creative&&xp_level(g->player.xp)<1)w->hint="More experience needed";
        return;
    }
    if(!a.kind||(!item[a.kind].uses&&plain_kind(a.kind)!=BOOK)){
        w->hint="Choose a tool, book or armor";return;
    }
    if(!b.kind){w->hint="Add material, gear or book";return;}
    int cap=item[a.kind].uses;
    a.n=1;
    if(cap&&repairable(a.kind,b.kind)){
        if(!a.wear){w->hint="Already fully repaired";return;}
        int amount=(cap+3)/4;
        w->n=w->levels=limit((a.wear+amount-1)/amount,1,b.n);
        a.wear=limit(a.wear-amount*w->n,0,cap-1);
    }else if((cap&&plain_kind(a.kind)==plain_kind(b.kind))||b.kind==BOOK_MAGIC){
        w->n=1;
        if(b.kind!=BOOK_MAGIC&&a.wear){
            a.wear=limit(a.wear+b.wear-cap-cap*12/100,0,cap-1);
            w->levels+=2;
        }
        int incompatible=0;
        for(int j=0;j<MAX_CHARMS&&b.ench[j];j++){
            Charm c=charms[b.ench[j]];
            int old=bonus(a,c.id),level=c.level+(old==c.level);
            const Spell *d=spells+c.id;
            level=limit(level,1,d->cap);
            if(add_charm(&a,c.id,level))w->levels+=level*(b.kind==BOOK_MAGIC?d->book_cost:d->tool_cost);
            else if(!old)incompatible++;
        }
        if(!w->levels){
            w->hint=incompatible?"Incompatible enchantments":"No improvement";return;
        }
        w->levels+=incompatible;
    }else{w->hint="Incompatible materials";return;}
    w->out=a;w->required=w->levels;
    if(!g->creative&&w->levels>=40)w->hint="Too expensive";
    else if(!g->creative&&w->levels>xp_level(g->player.xp))w->hint="More experience needed";
}
/* The input slots point into the inventory until the result is taken.
 * A blank makes a second reference. Changing scale or freezing a survey
 * always creates an independent card, leaving the other copies alone. */
static void table_offer(Game *g,Work *w,Stack a,Stack b){
    Chart *p=chart_for(g,a);
    if(!p||!valid_stack(a)){w->hint=a.kind?"Map unavailable":"Select a filled map";return;}
    if(!b.n||!valid_stack(b)){w->hint="Select a blank map, paper or pane";return;}
    if(b.kind==EMPTY_MAP){w->out=a;w->n=1;return;}
    if(b.kind!=MAP_PAPER&&b.kind!=CLEAR_PANE){w->hint="Use paper or a clear glass pane";return;}
    if(chart_locked(p)){w->hint="This survey is locked";return;}
    if(b.kind==MAP_PAPER&&chart_scale(p)>=CHART_MAX_SCALE){w->hint="Maximum map size";return;}
    for(int i=0;i<MAX_CHARTS;i++)if(!g->world->personal.card[i]){
        w->out=a;w->out.style=i+1;w->n=1;return;
    }
    w->hint="Map book full";
}
static int table_finish(Game *g,Stack out){
    int from=g->spell_slot,material=g->second;
    if((unsigned)material>=BAG||material==from)return 0;
    Chart *p=chart_for(g,g->bag[from]);
    if(!p)return 0;
    Kind k=g->bag[material].kind;
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);
    if(!g->creative&&!take(bag+material,1))return 0;
    if(k==EMPTY_MAP){
        if(!add_stack(bag,BAG,out)){last_message(g,"Make room for the copy");return 0;}
    }else{
        if(!out.style||out.style>MAX_CHARTS||g->world->personal.card[out.style-1])return 0;
        Chart *next=calloc(1,sizeof *next);
        if(!next){last_message(g,"No room for another chart");return 0;}
        if(k==CLEAR_PANE){
            *next=*p;
            next->corner.y|=CHART_LOCK;
        }else{
            next->corner=p->corner;next->corner.y++;
            chart_outline(next,g->world->seed);
            memcpy(next->pins,p->pins,sizeof next->pins);
            for(int y=0;y<64;y++)for(int x=0;x<64;x++)
                next->ink[y+32][x+32]=chart_patch(p,x,y);
        }
        bag[from]=out;
        g->world->personal.card[out.style-1]=next;
    }
    memcpy(g->bag,bag,sizeof bag);
    g->second=-1;g->third=-1;g->auto_save=1;
    play_sfx(FX_CRAFT);
    last_message(g,k==EMPTY_MAP?"Map copied":k==CLEAR_PANE?"Map locked":"Map expanded");
    return 1;
}
void station_preview(Game *g,Work *w,int slot){
    Kind k=station_at(g);
    *w=(Work){0};
    Stack a=ingredient(g,g->spell_slot),b=ingredient(g,g->second),c=ingredient(g,g->third);
    if((g->spell_slot>=0&&(g->spell_slot==g->second||g->spell_slot==g->third))||
        (g->second>=0&&g->second==g->third)){w->hint="Choose separate items";return;}
    if(k==ENCHANT&&g->menu==ARCANA)enchant(g,w,a,slot);
    else if(g->menu!=FORGE||slot){w->hint="Station unavailable";return;}
    else if(k==STONECUTTER){
        if(!g->cut_from)w->hint="Choose a block to cut";
        else if(!cut_product(g,g->cut_into,&w->out))w->hint="Select a shape";
    }
    else if(k==CARTOGRAPHY_TABLE)table_offer(g,w,a,b);
    else if(k==SMITH)smithing(w,a,b,c);
    else if(k==GRIND)grind(w,a,b);
    else if(is_anvil(k))anvil(g,w,a,b);
    else w->hint="Station unavailable";
}
int station_apply(Game *g,int slot){
    Work w;station_preview(g,&w,slot);
    if(w.hint){last_message(g,w.hint);return 0;}
    if(!w.out.kind||!valid_stack(w.out)||(unsigned)g->spell_slot>=BAG||net_online())return 0;
    if(station_at(g)==STONECUTTER)return cut_action(g,0,0);
    if(station_at(g)==CARTOGRAPHY_TABLE)return table_finish(g,w.out);
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);
    int i=g->spell_slot;Kind station=station_at(g);
    if(!take(bag+i,1))return 0;
    if(!g->creative){
        if(w.n&&((unsigned)g->second>=BAG||!take(bag+g->second,w.n)))return 0;
        if(station==SMITH&&((unsigned)g->third>=BAG||!take(bag+g->third,1)))return 0;
        if(w.lapis&&!collect_cost(bag,LAPIS,w.lapis))return 0;
    }
    if(!bag[i].kind)bag[i]=w.out;
    else if(!add_stack(bag,BAG,w.out)){last_message(g,"Make room in your backpack");return 0;}
    TravelItems *c=&g->world->personal;
    int append=w.out.kind==NAMETAG&&w.out.style>c->name_count;
    if(append){
        TagName *p=realloc(c->names,sizeof *p*w.out.style);
        if(!p){last_message(g,"Not enough memory");return 0;}
        c->names=p;
    }
    if(!xp_spend(g,w.levels))return 0;
    if(append)c->names[c->name_count++]=cleaned_tag(g);
    g->inscribe=0;
    memcpy(g->bag,bag,sizeof bag);
    if(station==ENCHANT)g->extra.pack.table_seed=random_u(g)|1;
    if(w.refund&&!g->creative)xp_gain(g,w.refund+random_u(g)%(w.refund+1));
    if(is_anvil(station)&&!g->creative&&random_u(g)%100<12){
        int x,y,z;
        if(located(g->world,g->station-1,&x,&y,&z)){
            int broke=station==ANVIL+2;
            place(g->world,x,y,z,broke?AIR:station+1);
            if(broke){go_menu(g,PLAY);play_sfx(FX_STONE);}
        }
    }
    g->spell_slot=g->second=g->third=-1;
    g->auto_save=1;play_sfx(FX_CRAFT);
    last_message(g,w.out.kind==NAMETAG?name_text(g->world,w.out.style):item[w.out.kind].title);
    return 1;
}
