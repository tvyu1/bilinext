#ifndef BILI_SDK_API_FEED_H
#define BILI_SDK_API_FEED_H

#include <stdint.h>

int bs_feed_recommend(int page, char **out_json);
int bs_dyn_list(int only_video, int page, char **out_json);
int bs_hot_list(int page, char **out_json);
int bs_bangumi_episodes(int64_t season_id, char **out_json);

#endif /* BILI_SDK_API_FEED_H */
