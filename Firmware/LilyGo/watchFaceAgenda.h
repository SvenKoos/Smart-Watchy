/**
 * @file watchFace.h
 *
 */

#ifndef WATCH_FACE_AGENDA_H
#define WATCH_FACE_AGENDA_H

/*********************
 *      INCLUDES
 *********************/

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 * GLOBAL PROTOTYPES
 **********************/
void drawAgendaHeader(lv_obj_t *parent);
void drawAgendaWatchface(time_t now_utc_sec);
static void eventGestureAgendaCB(lv_event_t *e);
static void registerAgendaEvents(lv_obj_t *cont);

/**********************
 *      MACROS
 **********************/

#endif /*WATCH_FACE_AGENDA_H*/
