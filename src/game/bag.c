/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Native Mineclonia inventory, shaped and shapeless crafting and furnace. */
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Kind plain_kind(Kind k){return k==BOOK_MAGIC?BOOK:base_kind(k);}
static int supports(Kind k,int id){
    Kind b=plain_kind(k);if(b==CROSS_LOADED)b=CROSSBOW;
    return !!(ability(b)->allowed&effect_bit(id));
}
int valid_stack(Stack s){
    if(s.kind>=ITEMS||s.n>stack_limit(s.kind)||(!s.kind)!=(!s.n))return 0;
    if(s.kind==DECORATED_POT){if(!valid_pottery(pottery(s)))return 0;}
    else if(s.wear&&(!item[s.kind].uses||s.wear>=item[s.kind].uses))return 0;
    if(s.style&&s.kind!=DECORATED_POT){
        if(item[s.kind].armor){if(s.style>TEMPLATE_COUNT*MINERAL_COUNT)return 0;}
        else if(manuscript(s.kind)){if(!(s.style&63)||(s.style>>6)>(s.kind==WRITTEN?2:0))return 0;}
        else if(banner(s.kind)||shield_item(s.kind)){if(fabric_color(s.kind)<0)return 0;}
        else if(crate_base[s.kind]){if(s.n!=1)return 0;}
        else if(s.kind==STONE_COMPASS){if(s.style>MAX_STONES)return 0;}
        else if(s.kind==FILLED_MAP){if(s.style>MAX_CHARTS||s.n!=1)return 0;}
        else if(s.kind==BAD_OMEN){if(s.style>5)return 0;}
        else if(potion(s.kind).id){if(s.style>EXTENDED)return 0;}
        else if(!carries_name(s.kind)&&(base_kind(s.kind)!=CROSS_LOADED||s.style>3*(POT_COUNT-1)))return 0;
    }
    uint64_t seen=0;int gap=0;
    for(int j=0;j<MAX_CHARMS;j++){
        int ix=s.ench[j];if(!ix){gap=1;continue;}
        if(gap||ix>=CHARM_COUNT||s.n!=1)return 0;
        int id=charms[ix].id;
        if(!supports(s.kind,id)||(seen&(spells[id].conflict|effect_bit(id))))return 0;
        seen|=effect_bit(id);
    }
    return !seen||s.kind==BOOK_MAGIC||(item[s.kind].flags&TOOL);
}
/* Return success only for a new or stronger combination. The exported
 * support masks distinguish book-only spells from table offers. */
int add_charm(Stack *s,int id,int level){
    if(!s||!s->kind||s->kind>=ITEMS||s->n!=1||id<=0||id>=EN_COUNT||level<1||
       level>spells[id].cap||!supports(s->kind,id))return 0;
    int slot=0;
    for(;slot<MAX_CHARMS&&s->ench[slot];slot++){
        if(s->ench[slot]>=CHARM_COUNT)return 0;
        Charm c=charms[s->ench[slot]];
        if(c.id==id){if(c.level>=level)return 0;break;}
        if(spells[id].conflict&effect_bit(c.id))return 0;
    }
    if(slot==MAX_CHARMS)return 0;
    Kind b=plain_kind(s->kind);
    Kind k=b==BOOK?BOOK_MAGIC:item[b].enchanted;
    if(!k)return 0;
    s->kind=k;s->ench[slot]=spells[id].start+level-1;return 1;
}
void spell_line(char *out,size_t cap,Charm c){
    static const char *const numerals[]={""," I"," II"," III"," IV"," V"};
    const Spell *def=&spells[c.id];
    snprintf(out,cap,"%s%s",def->title,def->cap==1?"":numerals[c.level]);
}
int take(Stack *s,int n){
    if(n<=0||n>s->n)return 0;
    if(s->n==n)*s=(Stack){0};else s->n-=n;
    return 1;
}
/* Stackable wearables occupy one equipment position. A larger stack
 * cannot swap with a worn item because the remainder still needs its slot.
 * Existing stacks in old equipment slots can always be removed intact. */
int equip_single(Stack *slot,Stack *from){
    if(from->n>1){
        if(slot->kind)return 0;
        *slot=*from;slot->n=1;take(from,1);
    }else{
        if(!slot->kind&&!from->kind)return 0;
        Stack old=*slot;*slot=*from;*from=old;
    }
    return 1;
}
/* Only ground pickups may split the incoming stack. Crafting, shift-click
 * and exchanges keep their all-or-nothing contract. */
static int insert_stack(Stack *cells,int count,Stack add,int partial){
    if(!add.kind||add.kind>=ITEMS||!add.n)return 0;
    unsigned free=0,limit=stack_limit(add.kind);
    for(int i=0;i<count;i++){
        Stack c=cells[i];
        if(!c.kind)free+=limit;
        else if(same_item(c,add))free+=limit-c.n;
        if(free>=add.n)break;
    }
    if(!free||(!partial&&free<add.n))return 0;
    if(free<add.n)add.n=free;
    unsigned amount=add.n;
    for(int pass=0;pass<2;pass++)for(int i=0;i<count&&add.n;i++){
        Stack *s=cells+i;
        if((!s->kind)!=pass)continue;
        if(s->kind&&!same_item(*s,add))continue;
        unsigned n=limit-s->n;if(n>add.n)n=add.n;
        unsigned old=s->n;*s=add;s->n=old+n;add.n-=n;
    }
    return amount-add.n;
}
int add_stack(Stack *cells,int count,Stack add){
    return insert_stack(cells,count,add,0)>0;
}
int pickup_stack(Game *g,Stack *ground){
    return take(ground,insert_stack(g->bag,BAG,*ground,1));
}
/* Scan both halves before modifying either one. No partial transfer on a
 * failed shift-click, even when capacity is split across the dividing row. */
int store_pair(Store *a,Store *b,Stack add){
    if(!a||!b||a==b||!add.kind||add.kind>=ITEMS||!add.n)return 0;
    unsigned space=0,cap=stack_limit(add.kind);
    for(int j=0;j<54;j++){
        const Stack *p=j<27?a->cells+j:b->cells+(j-27);
        if(!p->kind||same_item(*p,add))space+=cap-p->n;
        if(space>=add.n)break;
    }
    if(space<add.n)return 0;
    for(int pass=0;pass<2;pass++)for(int j=0;j<54&&add.n;j++){
        Stack *p=j<27?a->cells+j:b->cells+(j-27);
        if((!p->kind)!=pass||(p->kind&&!same_item(*p,add)))continue;
        unsigned n=cap-p->n;if(n>add.n)n=add.n;
        unsigned old=p->n;*p=add;p->n=old+n;add.n-=n;
    }
    return !add.n;
}
int gain(Game *g,Kind k,int n){
    if(!k||k>=ITEMS||n<1||n>65535)return 0;
    if(!add_stack(g->bag,BAG,(Stack){k,n,.wear=0}))return 0;
    g->auto_save=1;return 1;
}
void award(Game *g,Kind k,int n,Vec at){
    if(!k||n<1)return;
    if(!gain(g,k,n))spawn_drop(g,at,(Stack){k,n,.wear=0});
    else{last_message(g,item[k].title);play_sfx(FX_POP);}
}
int wear_slot(Game *g,Stack *s,int points){
    int n=item[s->kind].uses;
    if(!n||g->creative||points<=0)return 0;
    int durability=bonus(*s,EN_UNBREAKING);
    while(points--){
        if(durability&&(!item[s->kind].armor||random_u(g)%10>=6)&&random_u(g)%(durability+1))continue;
        if(used(*s)+1>=n){
            if(base_kind(s->kind)==WINGS){last_message(g,"Elytra needs repair");return 0;}
            *s=(Stack){0};g->auto_save=1;last_message(g,"Equipment broke");return 1;
        }
        s->wear++;g->auto_save=1;
    }
    return 0;
}
void wear_tool(Game *g){wear_slot(g,selected(g),1);}
/* Abandon the previous tool without firing its release action or
 * transferring an active charge, zoom or guard to the next item. */
void change_hand(Game *g){
    cancel_meal(g);
    if(g->extra.bow_ticks||g->telescope||g->blocking){
        g->extra.bow_ticks=g->charge_slot=g->use_ticks=g->using_item=0;
        g->telescope=g->blocking=0;
    }
    g->dig_index=-1;g->dig_time=0;
}
void set_slot(Game *g,int index){
    int slot=((index%9)+9)%9;
    if(slot!=g->player.slot)change_hand(g);
    g->player.slot=slot;
    Stack held=*selected(g);
    if(held.kind)last_message(g,carries_name(held.kind)&&*name_text(g->world,held.style)?
                                   name_text(g->world,held.style):item[held.kind].title);
    else g->message_until=0;
}
void equip(Game *g,Kind k){
    if(!k||k>=ITEMS||!g->creative)return;
    change_hand(g);
    *selected(g)=(Stack){k,1,.wear=0};
    g->auto_save=1;
    set_slot(g,g->player.slot);
}
/* Match the item used to place this node. World states such as an upper
 * slab or open door aren't inventory items. Drops differ for e.g. ores. */
static Kind pick_kind(Kind k){
    if(shape_id[k])return shape_of(k)->part[0];
    if(is_sign(k))return sign_item(k);
    if(chest_base(k))return chest_base(k);
    if(ender_store(k))return ENDER_STORE;
    if(bookcase(k))return CARVED_SHELF;
    if(hearth(k))return hearth(k);
    Kind base=item[k].drop;
    if(base&&component[k]&&component[k]==component[base])return base;
    return k;
}
void pick(Game *g){
    Aim a=ray(g);
    if(!a.valid)return;
    Kind k=net_online()?a.kind:pick_kind(a.kind);
    if(!k)return;
    for(int i=0;i<9;i++)if(g->bag[i].kind==k){set_slot(g,i);return;}
    if(g->creative)equip(g,k);
    else for(int i=9;i<BAG;i++)if(g->bag[i].kind==k){
        change_hand(g);
        Stack s=*selected(g);*selected(g)=g->bag[i];g->bag[i]=s;
        g->auto_save=1;set_slot(g,g->player.slot);return;
    }
}
void start_inventory(Game *g,int creative_mode){
    static const Kind hot[]={GRASS,STONE,COBBLE,PLANK,WOOD,LEAVES,GLASS,BRICK,TORCH};
    g->creative=!!creative_mode;
    memset(g->bag,0,sizeof g->bag);memset(g->armor,0,sizeof g->armor);
    memset(g->grid,0,sizeof g->grid);g->held=(Stack){0};g->player.slot=0;
    if(g->creative)for(int i=0;i<9;i++)g->bag[i]=(Stack){hot[i],1,.wear=0};
}
static int matches(int what,int k){
    if(what>=0)return what==k;
    return k&&(item[k].groups&(1u<<(-1-what)));
}
static int loose(const Recipe *r,Kind *a,int n){
    int used=0,wanted=0;
    for(int pass=0;pass<2;pass++)for(int j=0;j<9;j++){
        int v=r->in[j];if(!v||(v<0)!=pass)continue;
        int i=0;while(i<n&&((used&(1<<i))||!matches(v,a[i])))i++;
        if(i==n)return 0;
        used|=1<<i;wanted++;
    }
    return wanted==n;
}
/* A filled map always occupies one slot. One original can supply a
 * batch of copies. Only the blanks are consumed, even on Shift-click. */
static int usable_input(const Game *g,const Recipe *r,Stack s){
    if(s.kind==QUILL&&s.style)return 0;
    if(r->product==WRITTEN&&s.kind==WRITTEN&&(s.style>>6)>=2)return 0;
    if(r->product==FILLED_MAP&&s.kind!=EMPTY_MAP)
        return s.n==1&&chart_for(g,s)!=NULL;
    return 1;
}
int match_grid(Game *g,int size){
    Kind a[9];int n=0,left=3,top=3,right=-1,bottom=-1;
    g->recipe=-1;g->result=(Stack){0};g->loom.keep=0;
    if(size!=2&&size!=3)return -1;
    /* Both grids use stride three. Never consume an unseen item if
     * opening a two-column grid interrupted an unfinished table recipe. */
    if(size==2&&(g->grid[2].kind||g->grid[5].kind||g->grid[6].kind||
        g->grid[7].kind||g->grid[8].kind))return -1;
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        Kind k=g->grid[y*3+x].kind;if(!k)continue;
        a[n++]=k;if(x<left)left=x;
        if(y<top)top=y;
        if(x>right)right=x;
        if(y>bottom)bottom=y;
    }
    if(!n)return -1;
    if(n==2&&base_kind(a[0])==base_kind(a[1])&&item[a[0]].uses){
        int total=0,cap=item[a[0]].uses;
        for(int i=0;i<9;i++)if(g->grid[i].kind)total+=used(g->grid[i]);
        int damage=bound(total-cap-cap/20,0,cap-1);
        g->result=(Stack){base_kind(a[0]),1,.wear=(uint16_t)damage};
        /* Combining worn equipment removes ordinary spells. A curse
         * on either piece survives, just as at a grindstone. */
        for(int i=0;i<9;i++)for(int j=0;j<MAX_CHARMS&&g->grid[i].ench[j];j++){
            Charm c=charms[g->grid[i].ench[j]];
            if(spells[c.id].flags&CURSE)add_charm(&g->result,c.id,c.level);
        }
        return g->recipe=RECIPES; /* the two-tool repair rule is shapeless */
    }
    int w=right-left+1,h=bottom-top+1;
    for(int i=0;i<RECIPES;i++){
        const Recipe *r=recipes+i;
        if(!r->width){if(!loose(r,a,n))continue;}
        else{
            if(w!=r->width)continue;
            int ok=0;
            for(int flip=0;flip<2&&!ok;flip++){
                ok=1;
                for(int j=0;j<9;j++){
                    int k=j<w*h?g->grid[(top+j/w)*3+left+(flip?w-1-j%w:j%w)].kind:0;
                    if(!matches(r->in[j],k)){ok=0;break;}
                }
            }
            if(!ok)continue;
        }
        g->recipe=i;g->result=(Stack){r->product,r->n,.wear=0};
        if(r->product==FILLED_MAP){
            for(int j=0;j<9;j++)if(g->grid[j].kind&&g->grid[j].kind!=EMPTY_MAP){
                if(!usable_input(g,r,g->grid[j])){
                    g->result=(Stack){0};return g->recipe=-1;
                }
                g->result=g->grid[j];
            }
        }
        if(banner(r->product)&&!r->width){
            if(!silk_grid(g,size)){g->result=(Stack){0};return g->recipe=-1;}
        }
        if(shield_item(r->product)&&!r->width){
            for(int j=0;j<9;j++)if(shield_item(g->grid[j].kind)){
                g->result=g->grid[j];g->result.kind=r->product;
            }
            for(int j=0;j<9;j++)if(banner(g->grid[j].kind))g->result.style=g->grid[j].style;
        }
        if(r->product==WRITTEN)for(int j=0;j<9;j++){
            if(g->grid[j].kind==QUILL&&g->grid[j].style){g->result=(Stack){0};return g->recipe=-1;}
            if(g->grid[j].kind!=WRITTEN)continue;
            unsigned style=g->grid[j].style;
            if((style>>6)>=2){g->result=(Stack){0};return g->recipe=-1;}
            g->result.style=style?style+64:0;
        }
        if(r->product==DECORATED_POT)for(int j=0;j<9;j++)pot_grid(&g->result,j,g->grid[j].kind);
        if(crate_base[r->product])for(int j=0;j<9;j++)if(crate_base[g->grid[j].kind])g->result.style=g->grid[j].style;
        if(tipped(r->product))for(int j=0;j<9;j++)if(potion(g->grid[j].kind).form==LINGER)g->result.style=g->grid[j].style;
        return i;
    }
    return -1;
}
static Kind empty_container(Kind k){return k==MILK?BUCKET:k==HONEY?BOTTLE:0;}
enum { TO_PACK=-3,TO_CURSOR=-2,TO_OFFHAND=-1 };
static int craft_to(Game *g,int count,int dest){
    int size=g->menu==WORKBENCH?3:2,n=0;Kind out=g->result.kind;
    while(n<count&&match_grid(g,size)>=0&&g->result.kind==out){
        Stack bag[BAG],grid[9];memcpy(bag,g->bag,sizeof bag);memcpy(grid,g->grid,sizeof grid);
        Stack hand=dest==TO_CURSOR?g->held:g->extra.pack.offhand;
        Stack *to=dest==TO_PACK?bag:dest>=0?bag+dest:&hand;
        int fits=add_stack(to,dest==TO_PACK?BAG:1,g->result);
        if(!fits&&dest!=TO_PACK){last_message(g,"Make room for the result");break;}
        for(int i=0;i<9&&fits;i++)if(grid[i].kind){
            if((out==WRITTEN||out==FILLED_MAP)&&grid[i].kind==out)continue;
            if(g->loom.keep==i+1)continue;
            Kind empty=empty_container(grid[i].kind);
            take(grid+i,1);
            if(!empty)continue;
            Stack back={.kind=empty,.n=1};
            if(!grid[i].kind)grid[i]=back;
            else fits=add_stack(bag,BAG,back);
        }
        if(!fits){last_message(g,"Backpack full");break;}
        if(banner(out)&&g->result.style>g->world->personal.fabric.n&&
           !silk_store(g->world,&g->loom.pending,g->result.style)){
            last_message(g,"No free patterns");break;
        }
        memcpy(g->bag,bag,sizeof bag);memcpy(g->grid,grid,sizeof grid);
        if(dest==TO_CURSOR)g->held=hand;
        if(dest==TO_OFFHAND)g->extra.pack.offhand=hand;
        n++;g->auto_save=1;
    }
    match_grid(g,size);
    if(n){
        if(dest==TO_CURSOR)g->message_until=0;
        else last_message(g,item[out].title);
        play_sfx(FX_CRAFT);
    }
    return n;
}
int craft(Game *g,int count){return craft_to(g,count,TO_PACK);}
static int requirements(const Game *g,const Recipe *r,Stack *a,int size){
    if(banner(r->product)&&!r->width)return 0; /* Position-dependent dye masks live at the loom or grid. */
    int n=0;
    for(int i=0;i<9;i++)if(r->in[i])n++;
    if(r->width>size||n>size*size)return 0;
    Stack result={.kind=r->product,.n=r->n};
    Kind returns[9];int back=0;
    for(int pass=0;pass<2;pass++)for(int i=0;i<9;i++){
        int v=r->in[i];if(!v||(v<0)!=pass)continue;
        if(r->width&&i/r->width>=size)return 0;
        int j=0;while(j<BAG&&(!matches(v,a[j].kind)||!usable_input(g,r,a[j])))j++;
        if(j==BAG)return 0;
        if(r->product==FILLED_MAP&&a[j].kind==FILLED_MAP){result=a[j];continue;}
        if(r->product==WRITTEN&&a[j].kind==WRITTEN){result.style=a[j].style?a[j].style+64:0;continue;}
        Kind empty=empty_container(a[j].kind);if(empty)returns[back++]=empty;
        if(shield_item(r->product)&&!r->width){
            if(shield_item(a[j].kind)){
                uint8_t style=result.style;result=a[j];result.kind=r->product;result.style=style;
            }
            if(banner(a[j].kind))result.style=a[j].style;
        }
        if(r->product==DECORATED_POT)pot_grid(&result,i,a[j].kind);
        if(crate_base[r->product]&&crate_base[a[j].kind])result.style=a[j].style;
        if(tipped(r->product)&&potion(a[j].kind).form==LINGER)result.style=a[j].style;
        take(a+j,1);
    }
    if(!add_stack(a,BAG,result))return 0;
    for(int i=0;i<back;i++)if(!add_stack(a,BAG,(Stack){.kind=returns[i],.n=1}))return 0;
    return 1;
}
/* Rehearse placement on copies. The visible grid is also a source of
 * materials, but a cursor stack stays in the player's hand. Each square
 * needs a uniform stack even when a recipe accepts several wood types. */
static int choose_input(const Game *g,const Recipe *r,int token,Stack *source,int count,Stack *out){
    for(int j=0;j<BAG+9;j++){
        Stack s=source[j];
        if(!s.kind||!matches(token,s.kind)||!usable_input(g,r,s))continue;
        if(r->product==FILLED_MAP&&s.kind==FILLED_MAP){*out=s;take(source+j,1);return 1;}
        if(count>stack_limit(s.kind))continue;
        int available=s.n;
        for(int k=j+1;k<BAG+9&&available<count;k++)if(same_item(source[k],s))available+=source[k].n;
        if(available<count)continue;
        *out=s;out->n=count;
        for(int k=j;k<BAG+9&&count;k++)if(same_item(source[k],s)){
            int n=count<source[k].n?count:source[k].n;
            take(source+k,n);count-=n;
        }
        return 1;
    }
    return 0;
}
static int plan(const Game *g,int index,int size,int copies,RecipeView *pattern,Stack *bag){
    memset(pattern,0,sizeof *pattern);
    if((unsigned)index>=RECIPES||(size!=2&&size!=3))return RECIPE_MISSING;
    const Recipe *r=recipes+index;
    if(banner(r->product)&&!r->width)return RECIPE_MISSING;
    int status=0,rows=0,filled=0,backpack=size==2;
    for(int j=0;j<9;j++)if(r->in[j]){
        filled++;
        if(r->width)rows=j/r->width+1;
    }
    if(r->width>3||rows>3)return RECIPE_MISSING;
    if(r->width>size||rows>size||filled>size*size){
        status=RECIPE_TABLE;size=3;
    }
    int width=r->width?r->width:size;
    for(int j=0,p=0;j<9;j++)if(r->in[j]){
        int m=r->width?j:p++;
        pattern->tokens[m/width*3+m%width]=r->in[j];
    }
    Stack source[BAG+9];
    memcpy(source,g->grid,sizeof g->grid);
    memcpy(source+9,g->bag,sizeof g->bag);
    /* An interrupted workbench may have left items outside the 2x2
     * grid. Put these away, but never consume an invisible ingredient. */
    if(backpack)for(int j=0;j<9;j++)if(j>=6||j%3==2)source[j]=(Stack){0};
    /* Reserve exact requirements first, then fill generic groups. */
    for(int pass=0;pass<2;pass++)for(int j=0;j<9;j++){
        int token=pattern->tokens[j];
        if(!token||(token<0)!=pass)continue;
        if(!choose_input(g,r,token,source,copies,&pattern->grid[j])){
            status|=1<<j;
            if(copies>1)return status;
        }
    }
    if(status)return status;
    for(int j=0;j<9;j++){
        Stack rest=backpack&&(j>=6||j%3==2)?g->grid[j]:source[j];
        if(rest.kind&&!add_stack(source+9,BAG,rest))return RECIPE_SPACE;
    }
    if(bag)memcpy(bag,source+9,sizeof g->bag);
    return 0;
}
int recipe_preview(const Game *g,int index,int size,RecipeView *pattern){
    int status=plan(g,index,size,1,pattern,NULL);
    /* An already filled grid can still be collected when a full bag
     * cannot accept the surplus from staging just one layer. */
    if(status==RECIPE_SPACE&&g->recipe==index&&g->result.kind)return 0;
    return status;
}
/* Picking an icon fills the existing grid, without consuming anything.
 * Further clicks add a layer, Shift fills as many layers as fit, and
 * the small Craft button combines placement and collection in one step. */
int recipe_place(Game *g,int index,int all,int quick){
    if((unsigned)index>=RECIPES||(g->menu!=BACKPACK&&g->menu!=WORKBENCH))return 0;
    int size=g->menu==WORKBENCH?3:2;
    int same=match_grid(g,size)==index;
    if(quick&&same&&!all)return craft(g,1);
    int copies=1;
    if(same&&!quick){
        copies=65;
        for(int j=0;j<9;j++)if(g->grid[j].kind&&g->grid[j].n<copies&&
            !(g->result.kind==FILLED_MAP&&g->grid[j].kind==FILLED_MAP))copies=g->grid[j].n;
        copies++;
    }
    RecipeView v;Stack next[BAG];
    int status=plan(g,index,size,1,&v,next);
    if(all&&(!status||status==RECIPE_SPACE)){
        /* A full bag may have room to return displaced materials only
         * after a larger stack is moved into the grid. */
        int upper=64;
        for(int j=0;j<9;j++)if(v.grid[j].kind&&v.tokens[j]>0&&stack_limit(v.grid[j].kind)<upper)
            upper=stack_limit(v.grid[j].kind);
        while(upper>1&&plan(g,index,size,upper,&v,next))upper--;
        status=upper==1?plan(g,index,size,1,&v,next):0;
    }else if(copies>1&&(!status||status==RECIPE_SPACE)){
        if(plan(g,index,size,copies,&v,next)){last_message(g,"No more sets fit");return 0;}
        status=0;
    }
    if(status){
        g->ghost_recipe=index+1;
        last_message(g,status&RECIPE_TABLE?"Needs a crafting table":status&RECIPE_SPACE?
            "Make room for the current ingredients":"Missing ingredients");
        return 0;
    }
    Stack before[9];memcpy(before,g->grid,sizeof before);
    memcpy(g->grid,v.grid,sizeof g->grid);
    const Recipe *r=recipes+index;
    if(match_grid(g,size)<0||r->product!=g->result.kind||r->n!=g->result.n){
        memcpy(g->grid,before,sizeof before);match_grid(g,size);
        last_message(g,"Try arranging the ingredients by hand");return 0;
    }
    if(quick){
        Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);memcpy(g->bag,next,sizeof next);
        int n=craft(g,all?64:1);
        if(!n){
            memcpy(g->grid,before,sizeof before);memcpy(g->bag,bag,sizeof bag);match_grid(g,size);
        }
        return n;
    }
    memcpy(g->bag,next,sizeof next);
    g->message_until=0;g->auto_save=1;play_sfx(FX_CLICK);return 1;
}
int recipe_available(Game *g,int index,int size){
    if((unsigned)index>=RECIPES)return 0;
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);return requirements(g,&recipes[index],bag,size);
}
int guided_craft(Game *g,int index){
    if((unsigned)index>=RECIPES)return 0;
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);
    if(!requirements(g,&recipes[index],bag,g->menu==WORKBENCH?3:2))return 0;
    memcpy(g->bag,bag,sizeof bag);g->auto_save=1;
    last_message(g,item[recipes[index].product].title);play_sfx(FX_CRAFT);return 1;
}
int tidy(Game *g){
    Stack temp[BAG];memcpy(temp,g->bag,sizeof temp);
    for(int i=0;i<10;i++){
        Stack s=i<9?g->grid[i]:g->held;
        if(s.kind&&!add_stack(temp,BAG,s)){
            if(g->creative)continue;
            last_message(g,"Make room in your backpack");return 0;
        }
    }
    memcpy(g->bag,temp,sizeof temp);memset(g->grid,0,sizeof g->grid);
    g->held=g->result=(Stack){0};g->recipe=-1;return 1;
}
int store_at(Level *w,int index,int make){
    if((unsigned)index>=(unsigned)w->count)return -1;
    int next=-1;
    for(int i=0;i<MAX_STORES;i++){
        if(w->stores[i].pos==index+1)return i;
        if(next<0&&!w->stores[i].pos)next=i;
    }
    if(make&&next>=0){
        w->displays.valid=0;w->stores[next]=(Store){.pos=index+1};
        if(w->land&&!(w->changed[index>>3]&(1<<(index&7))))trial_supply(w,w->stores+next,index);
        return next;
    }
    return -1;
}
static int transfer(Stack *a,Stack *b,int right){
    if(!a->kind&&!b->kind)return 0;
    if(!a->kind){ /* cursor picks up a stack or half of it */
        *a=*b;if(right)a->n=(a->n+1)/2;take(b,a->n);return 1;
    }
    if(!b->kind||same_item(*b,*a)){
        int n=right?1:a->n;
        if(n>stack_limit(a->kind)-b->n)n=stack_limit(a->kind)-b->n;
        if(!n)return 0;
        int old=b->n;*b=*a;b->n=old+n;take(a,n);return 1;
    }
    Stack t=*a;*a=*b;*b=t;return 1;
}
static Stack *cell_ptr(Game *g,int type,int n,Store *c,Store *other,int capacity){
    if(type==CELL_BAG&&(unsigned)n<BAG)return &g->bag[n];
    if(type==CELL_GRID&&(unsigned)n<9)return &g->grid[n];
    if(type==CELL_OFF&&n==0)return &g->extra.pack.offhand;
    if(type==CELL_ARMOR&&(unsigned)n<4)return &g->armor[n];
    if(type==CELL_STORE&&c&&(unsigned)n<(unsigned)capacity)return &c->cells[n];
    if(type==CELL_STORE&&other&&(unsigned)(n-27)<27)return &other->cells[n-27];
    return NULL;
}
static int wearable_slot(int type,Kind bin){
    return type==CELL_ARMOR||(type==CELL_STORE&&bin==ARMOR_STAND);
}
static int water_slot(int type,int n,Kind bin,Kind k){
    return type==CELL_STORE&&n==1&&hearth(bin)==FURNACE&&k==BUCKET;
}
/* The lower furnace cell takes one empty bucket for a wet sponge.
 * Left and right dragging must obey the same slot limit as a click. */
static int cell_limit(int type,int n,Kind bin,Kind k){
    return water_slot(type,n,bin,k)?1:stack_limit(k);
}
static int accepts(const Game *g,int type,int n,Kind bin,Stack in){
    if(!in.kind)return 1;
    if(wearable_slot(type,bin))return item[in.kind].slot==n+1;
    if(type!=CELL_STORE)return 1;
    if(g->menu==BREW)return brew_slot(in.kind,n);
    if(g->menu==OVEN)return n==1?(item[in.kind].fuel||water_slot(type,n,bin,in.kind)):!n&&prepare_item(bin,in.kind);
    return !crate_base[bin]||!crate_base[in.kind];
}
/* A drag is a preview, not a second inventory. Keep only slot numbers and
 * counts here. Save, disconnect or a failed drop always see the original
 * stacks. The active mouse seat resets these records on every menu change. */
typedef struct {uint8_t type,n,before,add;} Touch;
static struct {
    Game *owner;
    int menu,button,count,left;
    Store *first,*second;
    Stack from;
    Touch slots[BAG+54]; /* a full double chest and the player's bag */
} drag;
static struct {
    Game *owner;
    int64_t time;
    int type,n,fast;
    Stack first;
} clicked;
void bag_cancel(void){drag.owner=clicked.owner=NULL;}
int bag_dragging(Game *g){return drag.owner==g&&drag.menu==g->menu?drag.count:0;}
static int touch_index(int type,int n){
    for(int i=0;i<drag.count;i++)if(drag.slots[i].type==type&&drag.slots[i].n==n)return i;
    return -1;
}
Stack bag_cursor(Game *g){
    Stack s=g->held;
    if(bag_dragging(g))s.n=drag.left;
    return s.n?s:(Stack){0};
}
int bag_preview(Game *g,int type,int n,Stack *cell){
    if(!bag_dragging(g))return 0;
    int i=touch_index(type,n);if(i<0)return 0;
    *cell=drag.from;
    cell->n=drag.slots[i].before+drag.slots[i].add;
    return 1;
}
static int match_drag(Game *g){
    if(drag.owner!=g||drag.menu!=g->menu||!same_item(g->held,drag.from)||g->held.n!=drag.from.n)return 0;
    Store *a=active_container(g);
    return drag.first==a&&drag.second==second_container(g,a);
}
static Stack *destination(Game *g,int type,int n){
    if(type!=CELL_GRID&&type!=CELL_BAG&&type!=CELL_STORE&&type!=CELL_OFF)return NULL;
    Kind bin=storage_type(g,drag.first);
    if(type==CELL_STORE&&bin==ARMOR_STAND)return NULL;
    Stack *to=cell_ptr(g,type,n,drag.first,drag.second,drag.first?storage_capacity(bin):0);
    if(!to||!accepts(g,type,n,bin,g->held))return NULL;
    if(to->kind&&!same_item(*to,g->held))return NULL;
    if(to->n>=cell_limit(type,n,bin,g->held.kind))return NULL;
    return to;
}
void bag_visit(Game *g,int type,int n){
    if(!match_drag(g)||drag.count>=BAG+54||
       (drag.button!=BTN_MIDDLE&&drag.count>=drag.from.n)||touch_index(type,n)>=0)return;
    Stack *to=destination(g,type,n);
    if(!to)return;
    drag.slots[drag.count++]=(Touch){type,n,to->n,0};
    int cap=stack_limit(drag.from.kind);
    int per=drag.button==BTN_RIGHT?1:drag.button==BTN_MIDDLE?cap:drag.from.n/drag.count;
    drag.left=drag.from.n;
    for(int i=0;i<drag.count;i++){
        Touch *t=drag.slots+i;
        int room=cell_limit(t->type,t->n,storage_type(g,drag.first),drag.from.kind)-t->before;
        t->add=per<room?per:room;
        if(drag.button!=BTN_MIDDLE)drag.left-=t->add;
    }
}
static void changed_slots(Game *g,int grid,int stores){
    if(grid)match_grid(g,g->menu==WORKBENCH?3:2);
    if(stores){
        Store *a=active_container(g),*b=second_container(g,a);
        if((stores&1)&&a&&a->pos)mark_column(g->world,a->pos-1);
        if((stores&2)&&b&&b->pos)mark_column(g->world,b->pos-1);
        g->world->wiring.dirty=1;
    }
    g->auto_save=1;play_sfx(FX_CLICK);
}
int bag_finish(Game *g,int button){
    if(!bag_dragging(g)||drag.button!=button)return 0;
    int ok=match_drag(g)&&drag.count&&!net_online()&&(button!=BTN_MIDDLE||g->creative);
    drag.owner=NULL;
    if(!ok)return 0;
    /* A hopper, oven or brewing stand may have changed a slot since the
     * preview. Revalidate all destinations before writing the first one. */
    Stack *out[BAG+54];
    for(int i=0;i<drag.count;i++){
        Touch t=drag.slots[i];
        out[i]=destination(g,t.type,t.n);
        if(!out[i]||out[i]->n!=t.before)return 0;
    }
    int grid=0,stores=0;
    for(int i=0;i<drag.count;i++){
        Touch t=drag.slots[i];
        *out[i]=drag.from;
        out[i]->n=t.before+t.add;
        if(t.type==CELL_GRID)grid=1;
        if(t.type==CELL_STORE)stores|=t.n<27?1:2;
    }
    take(&g->held,drag.from.n-drag.left);
    changed_slots(g,grid,stores);return 1;
}
/* A double click draws partial stacks before whole stacks. Ignore armor,
 * crafting results and machinery outputs. Hidden crafting cells never
 * participate in the 2 x 2 backpack layout. */
static int gather(Game *g){
    int cap=stack_limit(g->held.kind),start=g->held.n,grid=0,stores=0;
    Store *a=active_container(g),*b=second_container(g,a);
    Kind bin=storage_type(g,a);
    int external=g->menu==CONTAINER&&a&&bin!=ARMOR_STAND?(b?54:storage_capacity(bin)):0;
    int craft=g->menu==WORKBENCH||g->menu==BACKPACK;
    for(int pass=0;pass<2&&g->held.n<cap;pass++)for(int i=0;i<external+9+BAG&&g->held.n<cap;i++){
        int n=i-external;
        Stack *s;
        if(n<0)s=i<27?a->cells+i:b->cells+(i-27);
        else if(n<9){
            if(!craft||(g->menu==BACKPACK&&(n>=6||n%3==2)))continue;
            s=g->grid+n;
        }else s=g->bag+n%BAG; /* backpack rows before the hotbar */
        if(!same_item(*s,g->held)||(s->n==cap)!=pass)continue;
        int amount=cap-g->held.n;
        if(amount>s->n)amount=s->n;
        if(!take(s,amount))continue;
        g->held.n+=amount;
        if(n<0)stores|=i<27?1:2;
        else if(n<9)grid=1;
    }
    if(start==g->held.n)return 0;
    changed_slots(g,grid,stores);return 1;
}
/* The first shift-click already moved one stack. Move each remaining
 * match only if the destination has room for it. Keep the cursor intact. */
static int move_matching(Game *g,int type,Stack match,Store *a,Store *b,Kind bin){
    int count=type==CELL_BAG?BAG:b?54:storage_capacity(bin),stores=0;
    if(type==CELL_BAG&&crate_base[bin]&&crate_base[match.kind])return 0;
    for(int i=0;i<count;i++){
        Stack *s=type==CELL_BAG?g->bag+i:i<27?a->cells+i:b->cells+(i-27);
        if(!same_item(*s,match))continue;
        if(type==CELL_STORE){
            if(!add_stack(g->bag,BAG,*s))continue;
            stores|=i<27?1:2;
        }else{
            if(!(b?store_pair(a,b,*s):add_stack(a->cells,storage_capacity(bin),*s)))continue;
            stores=b?3:1;
        }
        *s=(Stack){0};
    }
    if(!stores)return 0;
    changed_slots(g,0,stores);return 1;
}
/* A single keyboard chord performs the same operation as a timed pair
 * of clicks. Only plain storage, visible crafting cells and the bag are
 * valid sources. Never pull from an equipment or machine output slot. */
int bag_matching(Game *g,int type,int n,int transfer_all){
    bag_cancel();
    if(net_online()||(type!=CELL_BAG&&type!=CELL_GRID&&type!=CELL_STORE))return 0;
    Store *a=active_container(g),*b=second_container(g,a);
    Kind bin=storage_type(g,a);
    if(type==CELL_GRID&&g->menu!=WORKBENCH&&
       ((g->menu!=BACKPACK&&g->menu!=CONTENT)||n>=6||n%3==2))return 0;
    if(type==CELL_STORE&&(g->menu!=CONTAINER||!a||bin==ARMOR_STAND))return 0;
    Stack *s=cell_ptr(g,type,n,a,b,a?storage_capacity(bin):0);
    if(!s)return 0;
    if(transfer_all){
        if(!s->kind||g->menu!=CONTAINER||!a||bin==ARMOR_STAND||type==CELL_GRID)return 0;
        return move_matching(g,type,*s,a,b,bin);
    }
    if(g->held.kind){
        if(s->kind&&!same_item(*s,g->held))return 0;
        return gather(g);
    }
    if(!s->kind||stack_limit(s->kind)<2||!activate_cell(g,type,n,0,0))return 0;
    gather(g);return 1;
}
/* Return zero for the existing single click/swap path, one to consume a
 * gesture, and two after an immediate edit needing a recipe book refresh. */
int bag_click(Game *g,int type,int n,int button,int fast){
    Store *a=active_container(g),*b=second_container(g,a);
    Kind bin=storage_type(g,a);
    Stack *s=cell_ptr(g,type,n,a,b,a?storage_capacity(bin):0);
    int64_t now=msec();
    int again=clicked.owner==g&&clicked.type==type&&clicked.n==n&&clicked.fast==fast&&
              now>=clicked.time&&now-clicked.time<=250;
    bag_cancel();
    if(!s||net_online())return 0;
    if(button==BTN_LEFT){
        if(again&&fast&&g->menu==CONTAINER&&a&&bin!=ARMOR_STAND&&
           (type==CELL_BAG||type==CELL_STORE))
            return 1+move_matching(g,type,clicked.first,a,b,bin);
        if(again&&!fast&&g->held.kind&&same_item(g->held,clicked.first))
            return 1+gather(g);
        if(s->kind&&(fast||!g->held.kind)&&stack_limit(s->kind)>1){
            clicked.owner=g;clicked.type=type;clicked.n=n;
            clicked.fast=fast;clicked.time=now;clicked.first=*s;
        }
    }
    if(fast)return 0;
    if(button==BTN_MIDDLE){
        Stack src=g->held.kind?g->held:*s;
        /* Do not duplicate a linked container, map, written book or
         * equipment record when cloning a plain creative stack. */
        if(!g->creative||!src.kind||stack_limit(src.kind)<2||src.style||src.wear||rune(src))return 1;
        if(!g->held.kind){
            g->held=src;g->held.n=stack_limit(src.kind);
            changed_slots(g,0,0);return 2;
        }
    }else if(g->held.n<2)return 0;
    drag.owner=g;drag.menu=g->menu;drag.count=0;drag.button=button;
    drag.first=a;drag.second=b;drag.from=g->held;drag.left=g->held.n;
    bag_visit(g,type,n);
    if(drag.count)return 1;
    drag.owner=NULL;
    return button==BTN_MIDDLE;
}
int drop_from(Game *g,Stack *s,int all){
    if(!s->kind||net_online())return 0;
    Vec at=g->player.at,p=at;
    for(int step=1;step<=8;step++){
        Vec q={at.x+((sinq(g->player.yaw)*step)>>2),at.y-HALF,at.z+((cosq(g->player.yaw)*step)>>2)};
        if(!within(g->world,q.x>>16,q.y>>16,q.z>>16)||solid(block(g->world,q.x>>16,q.y>>16,q.z>>16)))break;
        p=q;
    }
    Stack d=*s;if(!all)d.n=1;
    if(!drop_if_room(g,p,d)){last_message(g,"Too many dropped items nearby");return 0;}
    take(s,d.n);g->auto_save=1;
    if(s==selected(g)&&!s->kind)change_hand(g);
    return 1;
}
/* A result slot can feed an existing stack on the cursor, even when
 * that stack is too full for all the output. Never insert into it. */
static int get_output(Stack *to,Stack *out,int split){
    if(!out->n||(to->kind&&!same_item(*to,*out)))return 0;
    int room=stack_limit(out->kind)-to->n;
    if(room<=0)return 0;
    int amount=split&&!to->n?(out->n+1)/2:out->n;
    if(amount>room)amount=room;
    if(!to->n){*to=*out;to->n=0;}
    to->n+=amount;take(out,amount);return 1;
}
/* Numbers and F keep wear, contents and enchantments. Check the
 * destination before moving either stack. */
int shortcut(Game *g,int type,int n,int dest){
    if(g->held.kind||net_online()||dest>8||dest< -3)return 0;
    if(type==CELL_OUTPUT)return dest>=TO_OFFHAND&&craft_to(g,1,dest);
    Store *c=active_container(g),*other=second_container(g,c);
    Kind bin=storage_type(g,c);
    Stack *slot=cell_ptr(g,type,n,c,other,c?storage_capacity(bin):0);
    if(!slot)return 0;
    if(type==CELL_ARMOR&&!g->creative&&bonus(*slot,EN_CURSE_OF_BINDING)){
        last_message(g,"Curse of Binding");return 0;
    }
    int oven_output=type==CELL_STORE&&n==2&&g->menu==OVEN;
    if(dest<= -2){
        if(!drop_from(g,slot,dest== -3))return 0;
    }else{
        Stack *hot=dest<0?&g->extra.pack.offhand:&g->bag[dest];
        if(slot==hot)return 0;
        if(oven_output){
            if(!get_output(hot,slot,0))return 0;
        }else if(!accepts(g,type,n,bin,*hot))return 0;
        else if(wearable_slot(type,bin)||water_slot(type,n,bin,hot->kind)){
            if(!equip_single(slot,hot))return 0;
        }else{Stack s=*hot;*hot=*slot;*slot=s;}
    }
    if(type==CELL_GRID)match_grid(g,g->menu==WORKBENCH?3:2);
    if(type==CELL_STORE){
        if(oven_output)furnace_collect(g,c);
        Store *changed=n<27?c:other;
        g->world->wiring.dirty=1;
        if(changed&&changed->pos)mark_column(g->world,changed->pos-1);
    }
    g->auto_save=1;play_sfx(FX_CLICK);return 1;
}
int activate_cell(Game *g,int type,int n,int right,int fast){
    if(type==CELL_OUTPUT)return craft_to(g,fast?64:1,fast?TO_PACK:TO_CURSOR)>0;
    Store *c=active_container(g);
    Store *other=second_container(g,c);
    Kind bin=storage_type(g,c);int capacity=c?storage_capacity(bin):0;
    int rack=bin==ARMOR_STAND;
    Stack *cell=cell_ptr(g,type,n,c,other,capacity);
    if(!cell)return 0;
    if(g->menu==CONTAINER&&crate_base[bin]&&
       ((type==CELL_BAG&&fast&&crate_base[cell->kind])||(type==CELL_STORE&&crate_base[g->held.kind]))){
        last_message(g,"Cannot put a shulker inside another");return 0;
    }
    if(type==CELL_ARMOR&&!g->creative&&bonus(*cell,EN_CURSE_OF_BINDING)){
        last_message(g,"Curse of Binding");return 0;
    }
    int oven_output=type==CELL_STORE&&n==2&&g->menu==OVEN;
    if(fast&&cell->kind&&g->menu==OVEN&&c&&type==CELL_BAG){
        int ix=prepare_item(bin,cell->kind)?0:1;
        if(!ix&&item[cell->kind].fuel&&c->cells[0].kind&&
           (!same_item(*cell,c->cells[0])||c->cells[0].n>=stack_limit(cell->kind)))ix=1;
        if(!accepts(g,CELL_STORE,ix,bin,*cell))return 0;
        Stack *to=c->cells+ix;
        if(water_slot(CELL_STORE,ix,bin,cell->kind)){
            if(to->kind||!equip_single(to,cell))return 0;
        }else if(!get_output(to,cell,0))return 0;
    }else if(fast&&cell->kind&&oven_output){
        /* A full bag can still have a few matching spaces. Leave the
         * overflow in the machine and pay its credit exactly once. */
        int before=cell->n;
        for(int pass=0;pass<2&&cell->kind;pass++)for(int i=0;i<BAG&&cell->kind;i++){
            Stack *to=g->bag+i;
            if((!to->kind)==pass)get_output(to,cell,0);
        }
        if(before==cell->n)return 0;
    }else if(fast&&cell->kind){
        Stack *gear=NULL;
        if(type==CELL_BAG){
            int slot=item[cell->kind].slot;
            if(g->menu==CONTAINER&&rack){
                if(!slot||c->cells[slot-1].kind)return 0;
                gear=&c->cells[slot-1];
            }else if(other){if(!store_pair(c,other,*cell))return 0;}
            else if(g->menu==CONTAINER&&c){if(!add_stack(c->cells,capacity,*cell))return 0;}
            else if(g->menu==BREW&&c){
                int ix=brew_slot(cell->kind,0)?0:cell->kind==BLAZE_DUST&&!c->cells[4].kind?4:3;
                if(!brew_slot(cell->kind,ix)||!add_stack(c->cells+ix,ix?1:3,*cell))return 0;
            }else if(shield_item(cell->kind)&&!g->extra.pack.offhand.kind)g->extra.pack.offhand=*cell;
            else if(slot&&!g->armor[slot-1].kind)gear=&g->armor[slot-1];
            else if(!add_stack(g->bag+(n<9?9:0),n<9?27:9,*cell))return 0;
        }else if(!add_stack(g->bag,BAG,*cell))return 0;
        if(gear){if(!equip_single(gear,cell))return 0;}
        else *cell=(Stack){0};
    }else if(oven_output){
        if(!get_output(&g->held,cell,right))return 0;
    }else{
        if(!accepts(g,type,n,bin,g->held))return 0;
        if(g->held.kind&&(wearable_slot(type,bin)||water_slot(type,n,bin,g->held.kind))){
            if(water_slot(type,n,bin,g->held.kind)&&cell->kind==BUCKET)return 0;
            if(!equip_single(cell,&g->held))return 0;
        }else if(!transfer(&g->held,cell,right))return 0;
    }
    if(oven_output)furnace_collect(g,c);
    if(c&&(type==CELL_STORE||(type==CELL_BAG&&fast)))g->world->wiring.dirty=1;
    if(other&&(type==CELL_STORE||(type==CELL_BAG&&fast)))mark_column(g->world,other->pos-1);
    if(type==CELL_STORE&&c)mark_column(g->world,c->pos-1);
    if(type==CELL_BAG&&fast&&c&&(g->menu==CONTAINER||g->menu==OVEN||g->menu==BREW))mark_column(g->world,c->pos-1);
    if(type==CELL_GRID)match_grid(g,g->menu==WORKBENCH?3:2);
    g->auto_save=1;play_sfx(FX_CLICK);return 1;
}
/* Twentieths represent 0.1, 0.15 and 0.35 exactly. Smelting a stack
 * consumes no RNG until a player collects its combined experience. */
static unsigned smelt_credit(Kind input,Kind output){
    if(input==CACTUS)return 20;
    switch(output){
    case SCRAP:return 40;
    case DIAMOND:case EMERALD:case INGOT_GOLD:return 20;
    case COPPER:case IRON:return 14;
    case QUARTZ:return 4;
    case LAPIS:case DUST:return 14;
    case SPONGE:case 680: /* charcoal */ return 3;
    case 1061: /* popped chorus fruit */ return 2;
    case 1731: /* dried kelp */ return 2;
    default:return item[output].flags&FOOD?7:2;
    }
}
void furnace_collect(Game *g,Store *c){
    if(!c||!c->has_xp)return;
    unsigned credit=c->xp_twentieths;
    c->xp_twentieths=0;c->has_xp=0;
    if(c->pos)mark_column(g->world,c->pos-1);
    g->auto_save=1;
    if(!credit||credit>MAX_FURNACE_CREDIT||g->creative)return;
    unsigned reward=credit/20,part=credit%20;
    if(part&&random_u(g)%20<part)reward++;
    if(reward)xp_gain(g,(int)reward);
}
void furnaces(Game *g){
    Level *w=g->world;
    g->turntable=g->audible=0;
    for(int i=0;i<MAX_STORES;i++){
        Store *c=&w->stores[i];int p=c->pos-1;
        if(p<0)continue;
        if(w->blocks[p]==BEACON){beacon_tick(g,i);continue;}
        if(w->blocks[p]==JUKEBOX){spin_record(g,c);continue;}
        if(brewing(w->blocks[p])){brew_tick(g,c);continue;}
        Kind oven=w->blocks[p],base=hearth(oven);
        if(oven==CAMP+1||oven==SOUL_CAMP+1){cook_fire(g,c);continue;}
        if(!base)continue;
        int speed=base==FURNACE?1:2;
        Stack *in=c->cells,*fuel=in+1,*out=in+2;
        Kind result=prepare_item(oven,in->kind);
        if(c->recipe!=in->kind){c->progress=0;c->recipe=in->kind;}
        if(c->heat){mark_column(w,p);c->heat=c->heat>speed?c->heat-speed:0;}
        int work=result&&(!out->n||(out->kind==result&&out->n<stack_limit(result)));
        if(work&&!c->heat&&item[fuel->kind].fuel){
            mark_column(w,p);c->heat=bound(item[fuel->kind].fuel*20,1,65535);
            if(fuel->kind==LAVA_BUCKET)*fuel=(Stack){BUCKET,1,.wear=0};else take(fuel,1);
        }
        Kind lit=base+!!c->heat;
        if(lit!=oven){
            int x,y,z;
            if(located(w,p,&x,&y,&z))place(w,x,y,z,lit);
        }
        if(!work||!c->heat){
            if(c->progress){c->progress=c->progress>1?c->progress-2:0;mark_column(w,p);}
            continue;
        }
        c->progress+=speed;
        if(c->progress>=200){
            if(fuel->kind==BUCKET&&(in->kind==SPONGE+1||in->kind==SPONGE+2)&&fuel->n==1)
                *fuel=(Stack){.kind=in->kind==SPONGE+2?RIVER_BUCKET:WATER_BUCKET,.n=1};
            unsigned credit=c->has_xp&&c->xp_twentieths<=MAX_FURNACE_CREDIT?c->xp_twentieths:0;
            credit+=smelt_credit(in->kind,result);
            c->xp_twentieths=credit<MAX_FURNACE_CREDIT?credit:MAX_FURNACE_CREDIT;
            c->has_xp=1;
            take(in,1);out->kind=result;out->n++;
            c->progress=0;g->auto_save=1;w->wiring.dirty=1;
        }
    }
}
