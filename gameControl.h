#pragma once
// styr paddeln (1 = vänster, 0 = höger)
void player_movement(int direction);

// initiera boll/paddel/score
void init_game(void);

// kör ett tick (flytta bollen, kollisioner)
void game_tick(void);

// om du HAR en wait_reset någon annanstans:
void wait_reset(void);  // ta bort denna rad om du inte använder wait_reset
