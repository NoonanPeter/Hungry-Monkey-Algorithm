#include <stdlib.h>
#include <stdio.h>
#include "hungry_monkey.h"

#define MAX_PATH_MOVES FIELD_HEIGHT

struct PathFollowState {
    int moves[MAX_PATH_MOVES];
    int current_move_index;
    int path_length;
    int last_recalculation;
    int treats_collected_since_recalc;
};

static int evaluate_cluster(int field[][FIELD_WIDTH], int row, int col) {
    int cluster_value = 1;
    
    // Check all surrounding positions in a 3x3 grid for other treats
    for (int i = -1; i <= 1; i++) {
        for (int j = -1; j <= 1; j++) {
            // Skip the center position (the treat itself)
            if (i == 0 && j == 0) continue;
            
            int check_row = row + i;
            int check_col = col + j;
            
            // Check that position is within field boundaries
            if (check_row >= 0 && check_row < FIELD_HEIGHT && 
                check_col >= 0 && check_col < FIELD_WIDTH) {
                // If there's a treat nearby, increase the cluster value
                if (field[check_row][check_col] == TREAT_VAL) {
                    cluster_value++;
                }
            }
        }
    }
    
    return cluster_value;
}

static void calc_optimal_path(int field[][FIELD_WIDTH], int initial_monkey_col, struct PathFollowState *path_state) {
    
    static int matrix[MAX_PATH_MOVES + 1][FIELD_WIDTH];
    static int track_prev_col[MAX_PATH_MOVES + 1][FIELD_WIDTH];
    
    // Initialize the dynamic matrix with -1 (representing unvisited cells)
    for (int i = 0; i <= MAX_PATH_MOVES; ++i) {
        for (int j = 0; j < FIELD_WIDTH; ++j) {
            matrix[i][j] = -1;
        }
    }

    // Set the starting position score to 0
    if (initial_monkey_col >= 0 && initial_monkey_col < FIELD_WIDTH) {
        matrix[0][initial_monkey_col] = 0;
    } else {
        // If invalid starting position, use the middle of the field
        matrix[0][FIELD_WIDTH / 2] = 0;
        initial_monkey_col = FIELD_WIDTH / 2;
    }

    // Define possible moves for the monkey
    int possible_moves[] = {MOVE_FWD, MOVE_LEFT, MOVE_RIGHT};
    int num_possible_moves = sizeof(possible_moves) / sizeof(possible_moves[0]);

    // Parse the matrix top to bottom and identify treats
    // This creates a scoring matrix for each position at each step to find the optimal path
    for (int i_current_moves = 0; i_current_moves < MAX_PATH_MOVES; ++i_current_moves) {
        for (int j_curr = 0; j_curr < FIELD_WIDTH; ++j_curr) {
            // Skip positions we can't reach
            if (matrix[i_current_moves][j_curr] == -1) {
                continue;
            }

            // Try all possible moves from the current position
            for (int move_idx = 0; move_idx < num_possible_moves; ++move_idx) {
                int move = possible_moves[move_idx];
                int j_next = j_curr + move;

                // Check if the next position is within field boundaries
                if (j_next >= 0 && j_next < FIELD_WIDTH) {
                    // Parse treats from the matrix bottom-up:
                    // Calculate which row of treats will be at the bottom after i_current_moves+1 steps
                    int treat_original_row_idx = FIELD_HEIGHT - 1 - (i_current_moves + 1);
                    int current_treat_value = 0;

                    // Check if there's a treat at the position
                    if (treat_original_row_idx >= 0) {
                        if (field[treat_original_row_idx][j_next] == TREAT_VAL) {
                            // Use cluster evaluation instead of simple value 1
                            int cluster_score = evaluate_cluster(field, treat_original_row_idx, j_next);
                            current_treat_value = cluster_score;
                        }
                    }

                    // Add a small penalty for edge positions to avoid getting trapped
                    float edge_penalty = 0;
                    if (j_next == 0 || j_next == FIELD_WIDTH - 1) {
                        edge_penalty = 0.2; 
                    }

                    // Calculate the new score for this position
                    int new_score_for_j_next = matrix[i_current_moves][j_curr] + current_treat_value - edge_penalty;

                    // If this path is better than any previous path to this position, update it
                    if (new_score_for_j_next > matrix[i_current_moves + 1][j_next]) {
                        matrix[i_current_moves + 1][j_next] = new_score_for_j_next;
                        track_prev_col[i_current_moves + 1][j_next] = j_curr;
                    }
                }
            }
        }
    }

    // Reset path state information - preparing to follow the objective over multiple iterations
    path_state->path_length = MAX_PATH_MOVES;
    path_state->current_move_index = 0;
    path_state->treats_collected_since_recalc = 0;
    path_state->last_recalculation = 0;

    // Find the best ending position (highest score)
    int max_final_score = -1;
    int best_col_at_end = initial_monkey_col;

    for (int j = 0; j < FIELD_WIDTH; ++j) {
        if (matrix[MAX_PATH_MOVES][j] > max_final_score) {
            max_final_score = matrix[MAX_PATH_MOVES][j];
            best_col_at_end = j;
        }
    }

    // If no good path found, just stay in place
    if (max_final_score <= 0 && matrix[MAX_PATH_MOVES][initial_monkey_col] <= 0) {
        for (int i = 0; i < MAX_PATH_MOVES; ++i) {
            path_state->moves[i] = MOVE_FWD;
        }
        return;
    }

    // Reconstruct the path by tracing backwards from the best ending position
    int current_col_for_backtrace = best_col_at_end;
    for (int i_move_step = MAX_PATH_MOVES; i_move_step >= 1; --i_move_step) {
        int prev_col = track_prev_col[i_move_step][current_col_for_backtrace];
        // Calculate the move (difference between columns)
        path_state->moves[i_move_step - 1] = current_col_for_backtrace - prev_col;
        current_col_for_backtrace = prev_col;
    }
}

struct monkey_action move_monkey(int field[][FIELD_WIDTH], void *monkey_state) {
    struct PathFollowState *state = (struct PathFollowState *)monkey_state;
    struct monkey_action action;

    // Find the current position of the monkey in the field
    int current_monkey_col = -1;
    for (int j = 0; j < FIELD_WIDTH; ++j) {
        if (field[FIELD_HEIGHT - 1][j] == MONKEY_VAL) {
            current_monkey_col = j;
            break;
        }
    }
    // If monkey not found, assume middle position
    if (current_monkey_col == -1) {
        current_monkey_col = FIELD_WIDTH / 2;
    }

    // Use the state correctly: allocate memory when necessary for first-time initialization
    if (state == NULL) {
        // Allocate memory for the path state
        state = (struct PathFollowState *)malloc(sizeof(struct PathFollowState));
        if (state == NULL) {
            // Memory allocation failed, just move forward
            action.move = MOVE_FWD;
            action.state = NULL;
            return action;
        }
        
        calc_optimal_path(field, current_monkey_col, state);
    } 
    
    // Check if we should recalculate the path (recalculate if we've reached the end of path or if a certain number of steps passed)
    if (state->current_move_index >= state->path_length || 
        state->current_move_index - state->last_recalculation > FIELD_HEIGHT / 2) {
        calc_optimal_path(field, current_monkey_col, state);
        state->last_recalculation = state->current_move_index;
    }

    // Follow the same objective over multiple iterations by getting the next move from our calculated path
    if (state->path_length > 0 && state->current_move_index < state->path_length) {
        action.move = state->moves[state->current_move_index];
        state->current_move_index++;
    } else {
        // Default to moving forward in case of error determining the best move
        action.move = MOVE_FWD;
    }

    // Track if we're about to collect a treat (for future strategy refinement)
    int next_col = current_monkey_col + action.move;
    if (next_col >= 0 && next_col < FIELD_WIDTH) {
        if (field[FIELD_HEIGHT - 2][next_col] == TREAT_VAL) {
            state->treats_collected_since_recalc++;
        }
    }
    
    // Return a correct monkey_action structure with the move and state to pass back to the main function
    action.state = state;
    return action;
}