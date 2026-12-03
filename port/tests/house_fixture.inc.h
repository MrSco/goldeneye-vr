/* The test house shared by house_nav_native.c and house_tiles_native.c */
/* A living room and a kitchen with a 12 cm wall between them and a door through it (each
 * room has its own frame, as Space Setup scans them), a window, a door out of the house,
 * a couch, a rug, a shelf up the wall, and a bedroom upstairs. */
static void build(GevrHouse *h, int withInnerDoor)
{
    static const float living[] = { 0, 0, 5, 0, 5, 4, 0, 4 };
    static const float kitchen[] = { 5.12f, 0, 8, 0, 8, 4, 5.12f, 4 };
    static const float bedroom[] = { 0, 0, 5, 0, 5, 4, 0, 4 };
    gevrHouseInit(h);
    gevrHouseAddRoom(h, 0.0f, 2.5f, living, 4);
    gevrHouseAddRoom(h, 0.0f, 2.5f, kitchen, 4);
    gevrHouseAddRoom(h, 2.8f, 5.3f, bedroom, 4);
    /* each room's four wall faces */
    gevrHouseAddWall(h, 0, 0, 0, 5, 0, 0, 2.5f, 0);
    gevrHouseAddWall(h, 0, 5, 0, 5, 4, 0, 2.5f, 0);
    gevrHouseAddWall(h, 0, 5, 4, 0, 4, 0, 2.5f, 0);
    gevrHouseAddWall(h, 0, 0, 4, 0, 0, 0, 2.5f, 0);
    gevrHouseAddWall(h, 1, 5.12f, 0, 8, 0, 0, 2.5f, 0);
    gevrHouseAddWall(h, 1, 8, 0, 8, 4, 0, 2.5f, 0);
    gevrHouseAddWall(h, 1, 8, 4, 5.12f, 4, 0, 2.5f, 0);
    gevrHouseAddWall(h, 1, 5.12f, 4, 5.12f, 0, 0, 2.5f, 0);
    gevrHouseAddWall(h, 2, 0, 0, 5, 0, 2.8f, 5.3f, 0);
    if (withInnerDoor) {
        gevrHouseAddOpening(h, 0, GEVR_HOUSE_DOOR, 5, 1.5f, 5, 2.4f, 0, 2.0f);
        gevrHouseAddOpening(h, 1, GEVR_HOUSE_DOOR, 5.12f, 2.4f, 5.12f, 1.5f, 0, 2.0f);   /* drawn the other way */
    }
    gevrHouseAddOpening(h, 1, GEVR_HOUSE_WINDOW, 6, 4, 7.5f, 4, 0.9f, 2.1f);
    gevrHouseAddOpening(h, 0, GEVR_HOUSE_DOOR, 1, 0, 1.9f, 0, 0, 2.0f);                  /* out of the house */
    gevrHouseAddBox(h, 0, "COUCH", 1.5f, 3.4f, 0.0f, 1.0f, 0.45f, 0.0f, 0.85f);
    gevrHouseAddBox(h, 0, "OTHER", 3.5f, 2.0f, 0.0f, 0.6f, 0.6f, 0.0f, 0.02f);           /* a rug */
    gevrHouseAddBox(h, 1, "OTHER", 7.6f, 2.0f, 0.0f, 0.3f, 0.8f, 1.8f, 2.2f);            /* a shelf */
    gevrHouseAddBox(h, 2, "BED", 2.5f, 2.0f, 0.0f, 1.0f, 1.0f, 2.8f, 3.3f);              /* upstairs */
}

