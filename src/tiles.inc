/* The launcher's pictures, one per tile, 28 columns by 5 rows. A smaller tile shows the middle of the same
 * picture: columns go evenly from both sides, the top row goes first and then the bottom one. So whatever
 * tells what a picture is stands in the middle 12 columns and the middle 3 rows.
 * Below each picture is its colour key: letters of ink[], '.' where nothing is drawn. '@' hides the moon.
 * Each letter has two colours: the first about 30% darker, as near as the palette comes, for the tiles that are
 * not chosen, and the full one for the tile that is. */
static const uint8_t ink[2][26] = {{
    235, 237, 242, 248,
    238, 60,  103, 247,
    24,  60,  67,  103,
    58,  65,  65,
    52,  88,  94,  136, 144,
    239, 94,  137,
    97,  60,  137,
}, {
    237, 240, 246, 255,      /* a-d  shadow to white */
    60,  103, 146, 189,      /* e-h  land and clouds, dark to moonlit */
    25,  67,  110, 153,      /* i-l  water, deep to bright */
    64,  71,  108,           /* m-o  reeds, leaves, pines */
    88,  124, 172, 221, 230, /* p-t  embers to flame, moonlight */
    95,  137, 180,           /* u-w  wood and sand, dark to bright */
    183, 97,  223,           /* x-z  blossom, violet, lamplight */
}};
static const uint8_t aurora_ink[2][26] = {{
    53,  237, 237, 237,
    60,  24,  23,  22,
    97,  61,  30,  29,  65,  71,
    240, 238,
}, {
    54,  24,  23,  22,           /* a-d  faint: violet to green */
    97,  61,  30,  29,           /* e-h  the rays */
    140, 104, 73,  79,  78, 120, /* i-n  their bright hem */
    66,  60,                     /* o-p  snow */
}};

static const Tile tiles[] = {
    {"night", NULL, 0, 0, ink,
     "  ·       '         ·     * \n"
     "     '    *   /\\       '    \n"
     "  ·     .-.  / \\\\  +   /\\   \n"
     "    ,-./   `/   \\\\_   /  \\_ \n"
     "_,-´       /    \\  `-´     `\n",
     "..b.......b.........b.....d.\n"
     ".....b....d...hb.......b....\n"
     "..b.....ffb..h.bb..c...fb...\n"
     "....ffef...fh...bbb...f..bb.\n"
     "efff.......h....a..bef.....b\n"},

    {"aurora", NULL, 0, 0, aurora_ink,
     "::·               ··::::::··\n"
     "|\\\\::··        ··:://////|||\n"
     " \\\\\\\\\\\\::....:://////////   \n"
     "    \\\\\\\\||||||////          \n"
     "__,-.___________________,-._\n",
     "aaa...............ccccdddddd\n"
     "eeeaaaa........ccccggghhhhhn\n"
     ".iiieeeeebbbbbbbgggllllmm...\n"
     "....iiijjjjkkkkkll..........\n"
     "opppooooooooooooooooooopppoo\n"},

    {"clouds", NULL, 11, 1, ink,
     "    '         ·        '    \n"
     "  ·                      ·  \n"
     "    _.--._         _.--._   \n"
     "_.-´      `-.  .-´´      `-.\n"
     "    _.--.._       _.-.__    \n",
     "....b.........b........b....\n"
     "..b......................b..\n"
     "....eeffff.........ggfffe...\n"
     "eeee......fgh..hggg......fee\n"
     "....eeeffff.......ffeeee....\n"},

    {"storm", NULL, 0, 0, ink,
     "         .--.    .-.        \n"
     "   .--.-(    )-.(   ).--.   \n"
     "  (____.___)_____)__.____)  \n"
     "   '  |     /_    '   |  '  \n"
     "  |     '    /  |   '     | \n",
     ".........ffff....eee........\n"
     "...eeeeff....hhhh...feeee...\n"
     "..eeeeeefffhhhhhhhffeeeeee..\n"
     "...b..b.....dd....b...b..b..\n"
     "..b.....b....d..b...b.....b.\n"},

    {"fire", NULL, 0, 0, ink,
     "          ,        .        \n"
     "        '   ) )\\   (        \n"
     "          .( /~=\\ ) `       \n"
     "        ,  \\(=oeeo=)/  .    \n"
     "     (o)--_.`-=aa=-´_.--.__ \n",
     "..........p........p........\n"
     "........p...p.qq...p........\n"
     "..........pq.rssr.q.p.......\n"
     "........p..qrssttssrq..p....\n"
     ".....vuvvvuuursttsruuvvvuuu.\n"},

    {"fireflies", NULL, 0, 0, ink,
     "    #   ,            ·  #   \n"
     "    #   |\\    '      #  |   \n"
     "\\   | \\ |   ' o '    |\\ |  /\n"
     " \\  |  \\|     '   °  | \\|/  \n"
     "  \\ |   | ._________ |  |   \n",
     "....v...m............b..v...\n"
     "....v...mm....w......v..m...\n"
     "m...m.m.m...u.t.u....mm.m..m\n"
     ".m..m..mm.....w...w..m.mmm..\n"
     "..m.m...m.aaaaaaaaaa.m..m...\n"},

    {"snow", NULL, 0, 0, ink,
     " *      ·     ,     *     · \n"
     "    ,     *  /|\\      ,     \n"
     " · /|\\   ·  /~|~\\  · /|\\  * \n"
     "  /~|~\\    //~|~\\\\  /~|~\\   \n"
     "_/_/|\\_\\__/__/|\\__\\/_/|\\_\\__\n",
     ".d......b.....o.....d.....b.\n"
     "....o.....d..onn......o.....\n"
     ".b.onn...b..odndn..b.onn..d.\n"
     "..odndn....oodndnn..odndn...\n"
     "cocomnncccocoomnnccnocmnncnc\n"},

    {"desert", NULL, 15, 1, ink,
     "     ·               '      \n"
     "  '                      ·  \n"
     "        _.-´`-._            \n"
     "  __.-´´   \\   @`-.__   _.-´\n"
     "-´    _.--´´´`-._    `-´    \n",
     ".....b...............b......\n"
     "..b......................b..\n"
     "........wwwwvvuu............\n"
     "..vvwwww...u....uuuuu...uvvv\n"
     "vv....wwwwwwwuuuu....uuu....\n"},

    {"rain", NULL, 0, 0, ink,
     " |   '    |  ·    :     |   \n"
     " |     °  |       |  o  |  '\n"
     " 0  '     |   o   |     |   \n"
     "    |    ( )  ¯   0  ·  0   \n"
     " '  |     ¯    '      °     \n",
     ".a...b....a..b....e.....a...\n"
     ".e.....f..e.......e..k..e..b\n"
     ".l..b.....f...k...f.....f...\n"
     "....a....l.l..e...l..b..l...\n"
     ".b..e.....k....b......f.....\n"},

    {"ocean", NULL, 11, 1, ink,
     "   ·                    '   \n"
     "       '              ·     \n"
     "___________      ___________\n"
     "  ~~~-     -====-     ~~~~  \n"
     "-~~    ~~~ @-==-@   -~    ~~\n",
     "...b....................b...\n"
     ".......b..............b.....\n"
     "eeeeeeeffff......ffffeeeeeee\n"
     "..iiii.....sttttt.....iiii..\n"
     "jii....iii..stts....ii....ij\n"},

    {"lake", NULL, 0, 0, ink,
     "  ·       '         ·    *  \n"
     "    .-.      /\\     .-.     \n"
     "__.´___`-.__/_\\\\__.´___`^_^^\n"
     "  `.   .-´  \\  /  `.   ´v vv\n"
     "    `-´      \\/  -===-´     \n",
     "..b.......b.........b....d..\n"
     "....ffb......hb.....feb.....\n"
     "bbffbbbbbbbbhbbbbbffbbbbmbmm\n"
     "..aa...aaa..b..a..aa...aa.aa\n"
     "....aaa......ba..sttsra.....\n"},

    {"pond", NULL, 0, 0, ink,
     "  ·       ~~~        ~~     \n"
     "     ,-.      ^       .-.   \n"
     "    (_,_)  _.\\|/._   (_´_)  \n"
     " ~~~    ,-.`\\|/´.-.      ~~ \n"
     "   ~~   `---------´  ~~~    \n",
     "..b.......iii........ii.....\n"
     ".....mmm......x.......mmm...\n"
     "....mmmmm..yyxdxyy...mmmmm..\n"
     ".iii....nnnyxdxynnn......ii.\n"
     "...ii...nnnnnnnnnnn..iii....\n"},

    {"cave", NULL, 0, 0, ink,
     "¯¯¯\\  /¯¯¯\\     /¯¯¯\\  /¯¯¯¯\n"
     "    \\/     \\   /     \\/     \n"
     "            \\ /             \n"
     "             '              \n"
     "________ ( ( _ ) ) _________\n",
     "vvvu..vvvvu.....vvvvu..vvvvv\n"
     "....uv.....u...v.....uv.....\n"
     "............u.v.............\n"
     ".............l..............\n"
     "aaaaaaaa.i.k.l.k.i.aaaaaaaaa\n"},

    {"deep", NULL, 0, 0, ink,
     "  ·      .        °         \n"
     "          .-´¯`-.           \n"
     "  °      (__.-.__)   ,-.  · \n"
     "          | ( ) |    '|'    \n"
     "     ·    ( |  )|     '     \n",
     "..b......b........j.........\n"
     "..........lllllll...........\n"
     "..j......kkkkkkkkk...vvv..b.\n"
     "..........k.j.j.k....uuu....\n"
     ".....b....j.i..ij.....u.....\n"},

    {"random", "a different scene every time", 0, 0, ink,
     "                            \n"
     "        .---.  .---.        \n"
     "        |o o|  | o |        \n"
     "        '---'  '---'        \n"
     "                            \n",
     "............................\n"
     "........wwwww..wwwww........\n"
     "........wz.zw..w.z.w........\n"
     "........wwwww..wwwww........\n"
     "............................\n"},

    {"settings", "speed, activity, moon and eco mode", 0, 0, ink,
     "                            \n"
     "        ---o--------        \n"
     "        --------o---        \n"
     "        -----o------        \n"
     "                            \n",
     "............................\n"
     "........bbbzbbbbbbbb........\n"
     "........bbbbbbbbzbbb........\n"
     "........bbbbbzbbbbbb........\n"
     "............................\n"},
};
