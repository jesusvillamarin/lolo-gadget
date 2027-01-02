/* Lo que hace el dedo, y lo que deberia pasar. */
static int camina(float hz, float fuerza, int lee, int seg, float ruido)
{
    mov_pasos();
    for (int i = 0; i < seg * 1000; i += lee) { sim_ms += lee; float w = 6.2832f * hz * sim_ms / 1000, r = ruido * ((int)(esp_random() % 200) - 100) / 100.f; mov_dato(sim_ms, r, .2f + r, .98f + fuerza * (sinf(w) + .35f * sinf(2 * w + 1)) + r); }
    return mov_pasos();
}
static float cx(float k) { return 116 + 80 * cosf(k * 6.3f); }
static float cy(float k) { return 116 + 80 * sinf(k * 6.3f); }
static float bx(float k) { return 76 + 80 * k; }
static float by(float k) { return 140 + 30 * sinf(k * 3.14f); }
static float ox(float k) { return 88 + 4 * k; }
static float oy(float k) { return 92; }
static void guion(void)
{
    char b[200];
    /* pasos */
    static const struct { float hz, f; int lee; } P[] = { { 1.8f, .22f, 40 }, { 2.2f, .25f, 40 }, { 2.6f, .3f, 40 }, { 1.8f, .22f, 100 }, { 2.2f, .25f, 100 }, { 2.6f, .3f, 100 } };
    for (int i = 0; i < 6; i++) { int n = camina(P[i].hz, P[i].f, P[i].lee, 30, .03f), debe = P[i].hz * 30; snprintf(b, sizeof b, "pasos a %.1f por segundo leyendo cada %d ms: %d de %d", P[i].hz, P[i].lee, n, debe); revisa(abs(n - debe) <= debe / 6, b); }
    int q = camina(1, 0, 40, 60, .03f); snprintf(b, sizeof b, "quieta en la mano no suma (%d)", q); revisa(q == 0, b);
    camina(1, 0, 40, 3, 0);

    sim_hora = 1799006400 - sim_ms / 1000;      /* 2027-01-03, 3 de la tarde en Bogota */
    mascota_cargar(); mascota_abrir(sim_ms); espera(1500); foto("01_reposo");
    toca(396, 233); espera(300); foto("02_menu_juegos");
    toca(233, 118); espera(4000); foto("03_burbujas");
    revisa(mascota_atras(), "el boton sale del juego"); espera(300);
    toca(396, 233); espera(200); toca(126, 303); espera(2600); foto("04_estatuas_baila");
    for (int i = 0; i < 2000 && mascota_ocupada(); i++) { espera(40); if (i == 300) foto("05_estatuas"); }
    revisa(DI.juego == 1, "gano a las estatuas quedandose quieta"); revisa(diario_cuantos() == 1, "gano un sticker");
    espera(200);
    /* moviendose no gana */
    espera(8000); DI.juego = 0; toca(396, 233); espera(200); toca(126, 303); s_golpe = .6f;
    for (int i = 0; i < 800 && mov_fuerza() < 9; i++) { espera(40); if (i == 330) foto("06_estatuas_uy"); }
    revisa(!DI.juego && mascota_ocupada(), "moviendose no gana a las estatuas"); s_golpe = 0; mascota_atras(); espera(3000); DI.juego = 1;
    toca(396, 233); espera(200); toca(340, 303); espera(1000); foto("07_respira_ini"); espera(3800); foto("08_respira_lleno"); espera(60000); revisa(!mascota_ocupada(), "respirar termina solo"); espera(500); foto("09_luego_de_respirar");
    toca(94, 128); espera(300); foto("10_mochila");
    toca(126, 303); espera(300); foto("11_disfraz"); toca(62, 233); espera(300); toca(404, 233); espera(700); foto("12_disfraz_puesto"); revisa(DI.cabeza == 1 && DI.cara == 4, "se puso el gorro y las gafas"); toca(233, 420); espera(400); foto("13_reposo_disfraz");
    DI.stickers = 0xA5B;
    toca(94, 128); espera(200); toca(340, 303); espera(300); foto("14_album"); toca(95 + 92, 95); espera(700); foto("15_album_grande"); mascota_atras();
    /* rutina de la noche */
    espera(300); toca(94, 128); espera(200); toca(233, 118); espera(900); foto("16_rutina");
    for (int i = 0; i < DI.r[1].n; i++) { toca(233, 380); espera(500); if (!i) foto("17_rutina_bien"); espera(1700); }
    revisa(DI.rut[1] == 2, "termino la rutina de la noche"); espera(1500); foto("18_gana"); espera(3000); foto("19_premio"); espera(7000); foto("20_despues");
    /* mensaje de papa */
    s_carta = CARTA_NUEVA; espera(300); foto("21_carta"); toca(372, 128); espera(1400); foto("22_oye_carta"); espera(4000); revisa(s_carta == CARTA_OIDA, "oyo el mensaje");
    /* crece */
    DI.hoy = 0; DI.cuidado = 199; DI.etapa = 1; DI.cabeza = DI.cara = -1; diario_cuidar(2); revisa(DI.etapa == 2, "crecio a flor"); espera(900); foto("23_crecio"); espera(3500); foto("24_flor");
    DI.etapa = 3; espera(200); foto("25_arbol"); DI.etapa = 1; espera(200); foto("26_brote");
    for (int i = 0; i < 8; i++) { DI.cabeza = i < 4 ? i : -1; DI.cara = i < 4 ? -1 : i; espera(400); snprintf(b, sizeof b, "3%d_disfraz", i); foto(b); }
    DI.cabeza = DI.cara = -1;
    s_bat = 10; espera(31000); foto("27_poca_bateria"); s_bat = 80; espera(31000); foto("28_bateria_bien");
    /* limite del dia */
    diario_plan("{\"t\":\"plan\",\"limite\":15,\"extra\":0,\"dia\":\"2027-01-03\",\"noche\":null,\"rutinas\":[{\"hora\":-1,\"pasos\":[10,3]},{\"hora\":-1,\"pasos\":[0,7]}]}");
    revisa(DI.limite == 15 && DI.r[0].n == 2 && DI.r[1].paso[1] == 7, "entiende el plan");
    DI.seg = 15 * 60 - 130; revisa(!diario_descanso(), "aun queda tiempo"); espera(11500); foto("40_bosteza"); espera(125000); revisa(diario_descanso() && !diario_falta(), "se acabo el tiempo"); foto("41_descansa"); revisa(!mascota_ocupada(), "descansando deja dormir la pantalla");
    toca(396, 233); espera(300); revisa(!mascota_ocupada(), "descansando no abre juegos");
    toca(94, 128); espera(300); foto("42_rutina_descansando"); mascota_atras(); espera(300);
    diario_plan("{\"t\":\"plan\",\"limite\":15,\"extra\":10,\"dia\":\"2027-01-03\",\"noche\":null,\"rutinas\":[]}"); espera(600); revisa(!diario_descanso(), "papa dio diez minutos mas"); foto("43_otra_vez"); revisa(DI.r[1].n == 2, "un plan sin rutinas conserva las que habia");
    DI.seg = 4000; revisa(diario_descanso(), "limite otra vez"); diario_perdonar(); revisa(diario_falta() > 500 && diario_falta() <= 660, "volver a entrar con el PIN da diez minutos");
    /* otro dia, y hora de dormir */
    sim_hora += 24 * 3600; espera(200); revisa(DI.seg == 0 && !DI.rut[1] && DI.dia == 20270104, "al otro dia empieza de cero");
    diario_plan("{\"t\":\"plan\",\"limite\":0,\"extra\":0,\"dia\":\"2027-01-04\",\"noche\":[1200,390],\"rutinas\":[]}"); revisa(!diario_descanso(), "a las tres puede jugar");
    sim_hora += 8 * 3600; revisa(diario_descanso(), "a las once de la noche duerme"); sim_hora += 6 * 3600; revisa(diario_descanso(), "y a las cinco tambien"); sim_hora += 2 * 3600; revisa(!diario_descanso(), "a las siete ya no");
    /* aviso de rutina */
    snprintf(b, sizeof b, "{\"limite\":0,\"rutinas\":[{\"hora\":%d,\"pasos\":[4]},{\"hora\":-1,\"pasos\":[7]}]}", diario_minuto() + 1); diario_plan(b); espera(1000); mascota_abrir(sim_ms); espera(62000); foto("44_aviso_rutina"); toca(233, 380); espera(1800); revisa(DI.rut[0] != 0, "hizo la rutina que le avisaron");
    /* la hora de la rutina llega mientras juega */
    DI.rut[0] = DI.rut[1] = 0; snprintf(b, sizeof b, "{\"limite\":0,\"rutinas\":[{\"hora\":-1,\"pasos\":[4]},{\"hora\":%d,\"pasos\":[7]}]}", diario_minuto() + 1); diario_plan(b);
    espera(9000); toca(396, 233); espera(200); toca(233, 118); for (int i = 0; i < 9; i++) { espera(9000); toca(5, 5); }
    revisa(mascota_ocupada() && mascota_llama(), "jugando, el aviso espera"); mascota_atras(); espera(400); revisa(!mascota_llama(), "al salir del juego lo muestra, una sola vez"); foto("45_aviso_despues");
    espera(600); toca(233, 380); espera(1800); revisa(DI.rut[1] != 0, "y es la de la noche"); espera(9000);
    /* no se encadenan juegos con el tiempo cumplido */
    DI.limite = 15; DI.seg = 900; DI.extra = DI.perdon = 0; s_golpe = 0; espera(400); toca(94, 128); espera(900); toca(233, 380); espera(1700); toca(396, 233); espera(400); revisa(!mascota_atras(), "en la fiesta de la rutina no abre otro juego"); espera(9000); revisa(!mascota_juega(), "y vuelve a descansar");
    /* sin hora, el limite no dura para siempre */
    sim_hora = 0; for (int i = 0; i < 241; i++) { sim_ms += 60000; diario_rato(sim_ms, false); } revisa(!diario_descanso(), "sin saber la fecha, se renueva tras cuatro horas"); sim_hora = 1799179200 - sim_ms / 1000; espera(200);
    /* dibujo de papa */
    DI.limite = 0; espera(3000); s_ndib = 0; trazo(3, 5, 200, cx, cy); trazo(1, 3, 60, bx, by); trazo(5, 9, 2, ox, oy); s_carta = CARTA_NUEVA;
    espera(1800); foto("50_sobre_dibujo"); toca(372, 128); espera(1300); foto("51_dibujando"); revisa(s_carta == CARTA_NUEVA, "a medio dibujar aun no cuenta como visto"); espera(4000); foto("52_dibujo"); revisa(s_vista == 7, "visto al terminar");
    revisa(!mascota_juega(), "ver el dibujo no gasta tiempo de juego"); toca(233, 233); espera(300); foto("53_luego"); espera(3000); revisa(!mascota_ocupada(), "y vuelve a lo suyo");
    s_dib[s_ndib - 7] = 255; s_carta = CARTA_NUEVA; toca(372, 128); espera(9000); revisa(s_carta == CARTA_OIDA, "un trazo cortado no la daña"); toca(233, 233); espera(3000);
    s_ndib = 3; s_carta = CARTA_NUEVA; toca(372, 128); espera(400); revisa(!mascota_ocupada(), "un dibujo vacio se cierra solo"); s_ndib = 0; s_carta = CARTA_OIDA;
    /* regalos */
    { int st = DI.stickers, k = 0; while (st >> k & 1) k++;
      espera(3000); mascota_regalo(false, k); espera(1200); foto("54_regalo"); revisa(DI.stickers == (st | 1 << k), "llego el sticker de regalo"); espera(9000);
      for (k = 0; k < 8 && diario_tiene(k); k++) {} 
      if (k < 8) { mascota_regalo(true, k); revisa(diario_tiene(k), "y el disfraz"); espera(1200); foto("55_regalo_disfraz"); espera(9000); }
      st = DI.stickers; mascota_regalo(false, 12); mascota_regalo(true, -1); mascota_regalo(true, 1); espera(600); revisa(DI.stickers == st && !mascota_ocupada(), "lo que no existe o ya tenia no hace nada"); }
    char j[480]; diario_contar(j, sizeof j, true); puts(j); revisa(strlen(j) < 440, "el estado cabe");
    /* dedos al azar durante una hora, sin limite */
    DI.limite = 0; for (int i = 0; i < 9000; i++) { int x = esp_random() % LADO, y = esp_random() % LADO; pasa(40 + esp_random() % 300, true, x, y); espera(esp_random() % 500); if (i % 50 == 0) mascota_agitada(); if (i % 70 == 0) { mascota_hablar(true); espera(500); mascota_hablar(false); } if (i % 90 == 0) { s_carta = CARTA_NUEVA; s_ndib = i % 180 ? 0 : 440; } if (i % 400 == 0) mascota_atras(); }
    revisa(true, "una hora de dedos al azar sin errores de memoria");
}
