/*
 * main_loop.c: the game's main program: its start, the round from place to place, and the field's main loop. Everything
 * that happens on a place's map is one turn of that loop after another.
 */
#include <string.h>

#include "field/field.h"
#include "field/field_events.h"
#include "field/field_frame.h"
#include "lighting/lighting.h"
#include "menu/menu.h"
#include "movie/movie.h"
#include "sound/sound.h"
#include "system/quick_save.h"
#include "system/system.h"
#include "world/world.h"

/*
 * @routine C0:00BF FieldRunObjects
 * WHAT IT DOES: One frame of the objects: their scripts, the moving colours, their movement, their poses and their
 *   sprites. A script that leaves the place, or lets a movie come, is the last to run until that is done.
 */
void FieldRunObjects(void)
{
    if (field_leaves.way == WAY_NONE) {
        EventQueueObjects();
        EventRunQueue();
    }
    FieldMoveColours();
    ObjectsMoveAndShow();
    ObjectPosesRun();
    SpriteListBuild();
    FieldWavesStep();
}

/*
 * @routine C0:EC60 FieldWaitForBlank
 * WHAT IT DOES: Ends the main loop's frame. The count of the frames the leader has stood still goes on, held to ten
 *   bits.
 */
Flow FieldFrameEnds(void)
{
    field_party.still_frames = (field_party.still_frames + 1) & 0x3FF;
    return flow_wait();
}

/*
 * @routine C0:00EB FieldStandStillFrame, C0:00DE FieldBuildLines
 * WHAT IT DOES: One frame in which the map may scroll but no object moves.
 */
Flow FieldStandStillFrame(void)
{
    MapWalkAndScroll();
    FieldMoveColours();
    FieldWavesStep();
    return FieldFrameEnds();
}

/* The place as it is entered, dark, with everybody in it and what its scripts do first. */
static void set_up(void)
{
    FieldResetState();
    FieldTakeScreen();
    FieldLoadPlace();
    ObjectSpritesClear();
    EventMoviesForget();
    EventStartPlace();
    FieldForgetDoors();
}

/*
 * @routine C0:005D FieldRunPlace
 * WHAT IT DOES: Enters a place and runs it, the main loop of the field, until the party leaves it: game.arrival says
 *   for where.
 * HOW: Resets the field's state, loads the map, sets up the objects and their scripts, builds the picture and fades in.
 *   Then each turn: buttons pressed are gathered for the scripts, the buttons of the menus are looked at, whatever the
 *   scripts or the player have asked for is done (battle, exit, door, chest), the map scrolls, the talk button is
 *   looked at, windows and screen effects go on, the objects move, and that was the frame. Whoever leaves the place
 *   says so in field_leaves.
 */
Flow FieldRunPlace(void)
{
    enum { ENTER, SHOW, TURN, MENUS, REQUESTS, EFFECT, LEAVE, MOVIE_PLAYS, SCENE_RUNS };
    FlowStep *step = FLOW_ENTER_PLAIN();

    for (;;) {
        switch (step->at) {
        case ENTER:
            set_up();
            step->at = SHOW;
            // fall through
        case SHOW:
            if (field_leaves.way == WAY_NONE || field_leaves.way == WAY_MOVIE) {
                if (FieldShowPlace() == FLOW_WAITS) {
                    return FLOW_WAITS;
                }
            }
            step->at = field_leaves.way != WAY_NONE ? LEAVE : TURN;
            break;
        case TURN:
            script_pad_pressed |= pad_pressed;
            script_action_pressed |= buttons.pressed;
            step->at = MENUS;
            // fall through
        case MENUS:
            if (FieldCheckMenuButtons() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            if (field_leaves.way != WAY_NONE) {
                step->at = LEAVE;
                break;
            }
            step->at = REQUESTS;
            // fall through
        case REQUESTS:
            if (FieldDoRequests() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            if (field_leaves.way != WAY_NONE) {
                step->at = LEAVE;
                break;
            }
            MapWalkAndScroll();
            FieldCheckTalkButton();
            FieldRunTextWindow();
            step->at = EFFECT;
            // fall through
        case EFFECT:
            if (FieldStepEffect() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            FieldRunLetterLines();
            FieldRunObjects();
            if (field_leaves.way != WAY_NONE) {
                step->at = LEAVE;
                break;
            }
            step->at = TURN;
            return FieldFrameEnds();
        case LEAVE:
            switch ((FieldWay)field_leaves.way) {
            case WAY_MOVIE:
                step->at = MOVIE_PLAYS;
                break;
            case WAY_SCENE:
            case WAY_SCENE_AT_ONCE:
                step->at = SCENE_RUNS;
                break;
            case WAY_POWER_ON:
                system_restart();
                return flow_wait();
            default:
                field_screen.brightness = 0;
                return flow_done();
            }
            break;
        case MOVIE_PLAYS:
            if (MoviePlay((Movie)field_leaves.number) == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            field_leaves = (FieldLeaves){ .way = WAY_NONE };
            step->at = TURN;
            return FieldFrameEnds();
        default:
            if (EventLeaveForScene(field_leaves.number, field_leaves.way == WAY_SCENE_AT_ONCE) == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            return flow_done();
        }
    }
}

/*
 * @routine C0:000E FieldStartGame
 * WHAT IT DOES: The start of the game proper, after power on or when the party was beaten: nothing is known of any game
 *   but what the story's bytes had, the sound program starts, and the saved games are looked at.
 */
static void start_game(void)
{
    memset(&game, 0, offsetof(Game, story));
    last_saved_place = 0;
    play_time_stopped = false;
    SoundStart();
    MenuLookForSavedGames();
}

/*
 * @routine C0:0000 FieldEnter
 * WHAT IT DOES: The main program: starts the game and goes from place to place for good. The first is place 0, whose
 *   script brings the title and the choice of a file; or, if the pause screen has loaded a quick save by its place,
 *   that one.
 */
Flow GameMain(void)
{
    enum { START, NEXT, IN_PLACE, ON_WORLD };
    FlowStep *step = FLOW_ENTER_PLAIN();

    for (;;) {
        switch (step->at) {
        case START:
            start_game();
            if (!lighting_dev_warp()) {
                (void)quick_save_return();
            }
            step->at = NEXT;
            // fall through
        case NEXT:
            if (game.arrival.place >= WORLDS_END) {
                system_restart();       /* no way leads there: the original had its error screen for it */
                return flow_wait();
            }
            step->at = game.arrival.place >= FIRST_WORLD ? ON_WORLD : IN_PLACE;
            break;
        case IN_PLACE:
            if (FieldRunPlace() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            step->at = NEXT;
            break;
        default:
            if (WorldRun() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            step->at = NEXT;
            break;
        }
    }
}
