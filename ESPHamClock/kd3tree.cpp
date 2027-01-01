/* kd tree specifically for fast nearest-neighbor of lat and long.
 *
 * Each node splits the points below it in two halves, by x, y or z in turn.
 *
 * usage: call mkKD3NodeTree() once then nearestKD3Node() for each lookup; see unit test for usage.
 *
 * to build and run a stand-alone main test:
 *    g++ -Wall -O2 -std=c++17 -D_UNIT_TEST -o x.kd3tree kd3tree.cpp && ./x.kd3tree 
 */


#include <algorithm>            // before HamClock.h, which redefines byte

/* use HamClock.h but if unit test then define here what we need from it
 */

#if defined (_UNIT_TEST)


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>


#define _IS_UNIX

typedef struct {
    float lat, lng;                     // radians north, east
    float lat_d, lng_d;                 // degrees +N +E
} LatLong;


#define M_PIF   3.14159265F
#define ERAD_M  3959.0F                 // earth radius, miles


 
#define deg2rad(d)      ((M_PIF/180)*(d))
#define rad2deg(d)      ((180/M_PIF)*(d))

struct kd_node_t {
    float s[3];                         // xyz coords on unit sphere
    struct kd_node_t *left, *right;     // branches
    void *data;                         // user data
};
 
typedef struct kd_node_t KD3Node;


#else // !_UNIT_TEST

#include "HamClock.h"

#endif // !_UNIT_TEST




#if defined(_IS_UNIX)

/* transform an array of KD3Node into a proper kd3tree in place.
 * initial call with axis 0.
 */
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

/* free the given kd3 array and its data.
 * N.B. a is NOT the root node, it is the array of all nodes (the logical root could be anywhere)
 * N.B. call this only if the data elements were malloced.
 */
void freeKD3NodeTree (KD3Node *a, int n_a)
{
    for (int i = 0; i < n_a; i++)
        free (a[i].data);
    free (a);
}

 
/* given a kd3tree created with mkKD3NodeTree, find the closest entry to target.
 * initial call with axis 0 and *best NULL. *best_dist is the square of the distance, as nearestKD3Dist2Miles() wants.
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

/* handy convert ll.lat/lng to KD3Node
 */
void ll2KD3Node (const LatLong &ll, KD3Node *kp)
{
    float clat = cosf(ll.lat);
    kp->s[0] = clat*cosf(ll.lng);
    kp->s[1] = clat*sinf(ll.lng);
    kp->s[2] = sinf(ll.lat);
}

/* handy convert KD3Node to ll
 */
void KD3Node2ll (const KD3Node &n, LatLong *llp)
{
    llp->lat = asinf (n.s[2]);
    llp->lat_d = rad2deg(llp->lat);

    llp->lng = atan2f (n.s[1], n.s[0]);
    llp->lng_d = rad2deg(llp->lng);
}

/* handy convert nearestKD3Node() best_dist to earth distance in miles
 * this is actually the chordal distance, close enough especially for small distances.
 */
float nearestKD3Dist2Miles(float d)
{
    return (ERAD_M*sqrtf(d));
}

#endif // _IS_UNIX

 


#if defined (_UNIT_TEST)


// N nodes in test tree
#define N 1000000

#define rand1() (rand() / (float)RAND_MAX)

// set kp to a random location
void rand_pt (KD3Node *kp)
{
    LatLong ll;
    ll.lat = M_PIF*rand1() - M_PIF/2;
    ll.lng = 2*M_PIF*rand1() - M_PIF;
    ll2KD3Node (ll, kp);
}


int main(int ac, char *av[])
{
    int i;
    KD3Node testNode;
    KD3Node *root, *million;
    const KD3Node *found;
    float best_dist;
    int visited;
 
    million = (KD3Node*) calloc(N, sizeof(KD3Node));

    srand(time(NULL));
    for (i = 0; i < N; i++) {
        rand_pt (&million[i]);
        char buf[100];
        snprintf (buf, sizeof(buf), "%6d %g %g %g", i, million[i].s[0], million[i].s[1], million[i].s[2]);
        million[i].data = strdup(buf);
    }
 
    root = mkKD3NodeTree(million, N, 0);

    rand_pt(&testNode);
    visited = 0;
    found = NULL;
    best_dist = 0;
    visited = 0;
    nearestKD3Node(root, &testNode, 0, &found, &best_dist, &visited);
 
    printf(">> Million tree once\nsearching for (%g, %g, %g)\n"
            "found (%g, %g, %g) '%s' dist %g\nvisited %d nodes\n",
            testNode.s[0], testNode.s[1], testNode.s[2],
            found->s[0], found->s[1], found->s[2], (char*)found->data,
            sqrtf(best_dist), visited);
 
    /* search many random points in million tree to see average behavior.
     */

    int seen = 0, test_runs = 10000;
    struct timeval tv0, tv1;
    float worst_dist = 0;
    gettimeofday(&tv0, NULL);
    for (i = 0; i < test_runs; i++) {
        rand_pt(&testNode);
        found = NULL;
        best_dist = 0;
        nearestKD3Node(root, &testNode, 0, &found, &best_dist, &seen);
        if (best_dist > worst_dist)
            worst_dist = best_dist;
    }
    gettimeofday(&tv1, NULL);
    printf(">> Million tree %d times\n"
            "visited %d nodes for %d random findings (%f per lookup)\n"
            "worst dist %g\n",
            test_runs, seen, test_runs, seen/(float)test_runs, sqrtf(worst_dist));
    printf ("time %ld us\n", (tv1.tv_sec-tv0.tv_sec)*1000000 + (tv1.tv_usec-tv0.tv_usec));
 
    free(million);
 
    return 0;
}
 
 #endif // _UNIT_TEST
