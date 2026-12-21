/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#define MINI_PROJECT_NAME 13u
typedef struct { uint32_t id; char name[MINI_PROJECT_NAME]; } mini_project_label_t;
typedef struct { uint32_t count, free_bytes, size; char name[MINI_PROJECT_NAME]; } mini_project_info_t;
#ifdef FELUCCA_PROJECTS
static int mini_projects_info(mini_project_info_t *info);
static int mini_projects_label(uint32_t index, mini_project_label_t *label);
static int mini_projects_save(int as_new);
static int mini_projects_save_as(const char *name);
static int mini_projects_next_name(char *name);
static int mini_projects_load(uint32_t id);
static int mini_projects_rename(uint32_t id, const char *name);
static int mini_projects_delete(uint32_t id);
static int mini_projects_new(void);
#else
/* UI-only host fixtures do not provide the flash/audio HAL. */
static int mini_projects_info(mini_project_info_t *info) { memset(info,0,sizeof *info); return -2; }
static int mini_projects_label(uint32_t index, mini_project_label_t *label) { (void)index;(void)label;return -1; }
static int mini_projects_save(int as_new) { (void)as_new;return -2; }
static int mini_projects_save_as(const char *name) { (void)name;return -2; }
static int mini_projects_next_name(char *name) { (void)name;return -2; }
static int mini_projects_load(uint32_t id) { (void)id;return -2; }
static int mini_projects_rename(uint32_t id,const char *name) { (void)id;(void)name;return -2; }
static int mini_projects_delete(uint32_t id) { (void)id;return -2; }
static int mini_projects_new(void) { return -2; }
#endif
