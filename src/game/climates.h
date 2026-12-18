/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Native terrain families. The labels have their own registry and
 * never change a saved block ID or an existing generator's seed. */
#ifndef MCL_CLIMATES_H
#define MCL_CLIMATES_H
enum {
    BIO_BADLANDS,
    BIO_BAMBOO_JUNGLE,
    BIO_BASALT_DELTAS,
    BIO_BEACH,
    BIO_BIRCH_FOREST,
    BIO_CHERRY_GROVE,
    BIO_COLD_OCEAN,
    BIO_CRIMSON_FOREST,
    BIO_DAPPLED_FOREST,
    BIO_DARK_FOREST,
    BIO_DEEP_COLD_OCEAN,
    BIO_DEEP_DARK,
    BIO_DEEP_FROZEN_OCEAN,
    BIO_DEEP_LUKEWARM_OCEAN,
    BIO_DEEP_OCEAN,
    BIO_DESERT,
    BIO_DRIPSTONE_CAVES,
    BIO_END_BARRENS,
    BIO_END_HIGHLANDS,
    BIO_END_MIDLANDS,
    BIO_ERODED_BADLANDS,
    BIO_FLOWER_FOREST,
    BIO_FOREST,
    BIO_FROZEN_OCEAN,
    BIO_FROZEN_PEAKS,
    BIO_FROZEN_RIVER,
    BIO_GROVE,
    BIO_ICE_CAVES,
    BIO_ICE_SPIKES,
    BIO_JAGGED_PEAKS,
    BIO_JUNGLE,
    BIO_LUKEWARM_OCEAN,
    BIO_LUSH_CAVES,
    BIO_MANGROVE_SWAMP,
    BIO_MEADOW,
    BIO_MUSHROOM_FIELDS,
    BIO_NETHER_WASTES,
    BIO_OCEAN,
    BIO_OLD_GROWTH_BIRCH_FOREST,
    BIO_OLD_GROWTH_PINE_TAIGA,
    BIO_OLD_GROWTH_SPRUCE_TAIGA,
    BIO_PALE_GARDEN,
    BIO_PLAINS,
    BIO_RIVER,
    BIO_SAVANNA,
    BIO_SAVANNA_PLATEAU,
    BIO_SMALL_END_ISLANDS,
    BIO_SNOWY_BEACH,
    BIO_SNOWY_PLAINS,
    BIO_SNOWY_SLOPES,
    BIO_SNOWY_TAIGA,
    BIO_SOUL_SAND_VALLEY,
    BIO_SPARSE_JUNGLE,
    BIO_STONY_PEAKS,
    BIO_STONY_SHORE,
    BIO_SULFUR_CAVES,
    BIO_SUNFLOWER_PLAINS,
    BIO_SWAMP,
    BIO_TAIGA,
    BIO_THE_END,
    BIO_THE_VOID,
    BIO_WARM_OCEAN,
    BIO_WARPED_FOREST,
    BIO_WINDSWEPT_FOREST,
    BIO_WINDSWEPT_GRAVELLY_HILLS,
    BIO_WINDSWEPT_HILLS,
    BIO_WINDSWEPT_SAVANNA,
    BIO_WOODED_BADLANDS,
    BIO_COUNT
};
extern const char *const biome_names[BIO_COUNT];
int climate_habitat(unsigned seed,int x,int z,int structures);
int climate_height(unsigned seed,int x,int z,int structures);
int surface_biome(unsigned seed,int x,int z,int structures);
uint16_t climate_color(unsigned seed,int x,int z,int structures);
void climate_origin(unsigned seed,int structures,int *x,int *z);
int climate_column(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz,int structures);
void climate_approach(Land *l,unsigned seed,int sx,int sz);
int climate_load(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz,const Land *l);
int climate_refill(Level *w,int slot);
int climate_supply(Store *st,unsigned seed,int x,int y,int z);
int current_biome(const Game *g,int x,int y,int z);
int seasonal_climate(const Game *g,int x,int y,int z);
int dimension_column(Kind *p,int h,int y0,int region,unsigned seed,int cx,int cz);
int dimension_biome(int region,unsigned seed,int x,int z);
int seed_dimension_v2(Level *w,int region,unsigned seed);
int dimension_gateway(unsigned seed,int side,int *x,int *y,int *z);
int dimension_gateway_target(unsigned seed,int x,int y,int z,int *tx,int *ty,int *tz);
static inline int generated_structures(const Land *l){
    return l&&(l->natural<LAND_OPEN||l->natural==LAND_CLIMATE);
}
#endif
