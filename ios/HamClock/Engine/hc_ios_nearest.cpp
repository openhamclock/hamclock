/* Nearest point search for the iOS app, in place of the part of ESPHamClock/kd3tree.cpp inspired by Rosetta Code,
 * whose license, the GNU FDL, doesn't suit the App Store. Same functions, same use.
 *
 * Each node splits the points below it in two halves, by x, y or z in turn.
 */

#include <algorithm>            // before HamClock.h, which redefines byte

#include "HamClock.h"

KD3Node *mkKD3NodeTree (KD3Node *points, int n, int axis)
{
    if (n <= 0)
        return (NULL);
    KD3Node *mid = points + n/2;
    std::nth_element (points, mid, points + n,
        [axis] (const KD3Node &a, const KD3Node &b) { return (a.s[axis] < b.s[axis]); });
    mid->left = mkKD3NodeTree (points, mid - points, (axis+1)%3);
    mid->right = mkKD3NodeTree (mid + 1, points + n - (mid+1), (axis+1)%3);
    return (mid);
}

/* N.B. start with *best NULL. *best_dist is the square of the distance, as nearestKD3Dist2Miles() wants.
 */
void nearestKD3Node (const KD3Node *node, const KD3Node *target, int axis, const KD3Node **best, float *best_dist,
    int *n_visited)
{
    if (!node)
        return;
    ++*n_visited;

    float dist = 0;
    for (int i = 0; i < 3; i++)
        dist += (target->s[i] - node->s[i]) * (target->s[i] - node->s[i]);
    if (!*best || dist < *best_dist) {
        *best = node;
        *best_dist = dist;
    }

    // the target's own half first, the other only if it reaches closer than the best so far
    float past = target->s[axis] - node->s[axis];
    nearestKD3Node (past < 0 ? node->left : node->right, target, (axis+1)%3, best, best_dist, n_visited);
    if (past*past < *best_dist)
        nearestKD3Node (past < 0 ? node->right : node->left, target, (axis+1)%3, best, best_dist, n_visited);
}
