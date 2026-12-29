// Outros formatos de mod lidos da pasta: V-Slice (psych = 3) e Codename (psych = 4). Incluir depois de psych.h.
typedef struct { Psych j; const char *hard, *normal, *first; } VsNotes;

static void eng_push(Psych *j, double t, int lane, int player, double len, const char *type)
{
	if (t < 0 || lane < 0) return;
	if (j->count == j->cap) {
		const int cap = j->cap ? j->cap * 2 : 1024;
		Note *n = cap <= 40960 ? realloc(j->n, cap * sizeof *n) : 0;
		if (!n) return;
		j->n = n;
		j->cap = cap;
	}
	const int hurt = strstr(type, "Hurt") || strstr(type, "hurt");
	Note note = { (uint32_t)(t + .5), len < 0 ? 0 : len > 65535 ? 65535 : (int)len, lane % 4, hurt ? NOTE_HURT : 0, 0, 0 };
	note.player = player;
	j->n[j->count++] = note;
}
// proxima chave de um objeto; deixa o cursor no valor
static int eng_key(Psych *j, char *key, int cap)
{
	if (!js_more(j, '}')) return 0;
	const char *before = j->p;
	key[0] = 0;
	js_string(j, key, cap);
	js_space(j);
	if (*j->p == ':') j->p++;
	js_space(j);
	return j->p != before;
}
// lista de notas em objetos: {t,d,l,k} (V-Slice) ou {time,id,sLen,type} (Codename)
static void eng_notes(Psych *j, int vslice)
{
	if (!js_open(j, '[')) { js_skip(j); return; }
	while (js_more(j, ']')) {
		if (!js_open(j, '{')) return;
		char key[16], type[32] = "";
		double t = -1, d = -1, len = 0;
		while (eng_key(j, key, sizeof key)) {
			if (!strcmp(key, vslice ? "t" : "time")) t = js_number(j->p);
			else if (!strcmp(key, vslice ? "d" : "id")) d = js_number(j->p);
			else if (!strcmp(key, vslice ? "l" : "sLen")) len = js_number(j->p);
			else if (!strcmp(key, vslice ? "k" : "type") && *j->p == '"') { js_string(j, type, sizeof type); continue; }
			js_skip(j);
		}
		if (vslice) { if (d >= 0 && d < 8) eng_push(j, t, (int)d, d < 4, len, type); }
		else eng_push(j, t, (int)d, 0, len, type);
	}
}
static void eng_vslice(Psych *j)
{
	char key[24], diff[24];
	const char *notes = 0;
	double speed[3] = { 0, 0, 0 }; // hard, normal, qualquer
	if (!js_open(j, '{')) return;
	while (eng_key(j, key, sizeof key)) {
		if (!strcmp(key, "scrollSpeed") && js_open(j, '{')) {
			while (eng_key(j, diff, sizeof diff)) {
				const double v = js_number(j->p);
				speed[!strcmp(diff, "hard") ? 0 : !strcmp(diff, "normal") ? 1 : 2] = v;
				js_skip(j);
			}
			continue;
		}
		if (!strcmp(key, "notes")) notes = j->p;
		js_skip(j);
	}
	if (!notes) return;
	const char *pick[3] = { 0, 0, 0 };
	j->p = notes;
	if (!js_open(j, '{')) return;
	while (eng_key(j, diff, sizeof diff)) {
		pick[!strcmp(diff, "hard") ? 0 : !strcmp(diff, "normal") ? 1 : 2] = j->p;
		js_skip(j);
	}
	const int i = pick[0] ? 0 : pick[1] ? 1 : 2;
	if (!pick[i]) return;
	psych_speed = speed[i];
	j->p = pick[i];
	eng_notes(j, 1);
}
static void eng_codename(Psych *j)
{
	char key[24];
	if (!js_open(j, '{')) return;
	while (eng_key(j, key, sizeof key)) {
		if (!strcmp(key, "scrollSpeed")) { psych_speed = js_number(j->p); js_skip(j); continue; }
		if (strcmp(key, "strumLines") || !js_open(j, '[')) { js_skip(j); continue; }
		while (js_more(j, ']')) {
			if (!js_open(j, '{')) return;
			const int first = j->count;
			int type = -1;
			char k[16];
			while (eng_key(j, k, sizeof k)) {
				if (!strcmp(k, "notes")) eng_notes(j, 0);
				else { if (!strcmp(k, "type")) type = (int)js_number(j->p); js_skip(j); }
			}
			if (type != 0 && type != 1) j->count = first; // GF e linhas extras: fora
			else for (int i = first; i < j->count; i++) j->n[i].player = type;
		}
	}
}
static Note *eng_chart(const char *path, int format, int *count)
{
	long size;
	char *text = psych_slurp(path, &size, 8 * 1024 * 1024);
	if (!text) return 0;
	Psych j = { 0 };
	psych_speed = 0;
	j.p = !strncmp(text, "\xEF\xBB\xBF", 3) ? text + 3 : text;
	if (format == 3) eng_vslice(&j);
	else eng_codename(&j);
	free(text);
	if (!j.count) { snprintf(psych_why, sizeof psych_why, "0 notas em %ld bytes", size); free(j.n); return 0; }
	qsort(j.n, j.count, sizeof *j.n, psych_order);
	int kept = j.count > 20000 ? 20000 : j.count;
	*count = kept;
	return j.n;
}
static int eng_audio_open(const char *dir, const char *song, int format)
{
	char base[224], path[320];
	psych_audio_close();
	snprintf(base, sizeof base, "%ssongs" PSEP "%s" PSEP "%s", dir, song, format == 4 ? "song" PSEP : "");
	snprintf(path, sizeof path, "%sInst.ogg", base);
	if (!track_open(&psych_track[0], path)) return 0;
	snprintf(path, sizeof path, "%sVoices.ogg", base);
	if (track_open(&psych_track[1], path)) return 1;
	// V-Slice: Voices-<personagem>.ogg, ate duas
	snprintf(path, sizeof path, "%.*s", (int)strlen(base) - 1, base);
	void *d = opendir(path);
	struct dirent *e;
	int used = 1;
	while (d && used < 3 && (e = readdir(d))) {
		const size_t n = strlen(e->d_name);
		if (n < 11 || strncasecmp(e->d_name, "Voices-", 7) || strcasecmp(e->d_name + n - 4, ".ogg")) continue;
		snprintf(path, sizeof path, "%s%s", base, e->d_name);
		if (track_open(&psych_track[used], path)) used++;
	}
	if (d) closedir(d);
	return 1;
}
static void eng_add(Song *songs, int *count, int cap, const Song *s, const char *mod)
{
	if (!psych_add(songs, count, cap, s->folder, mod)) return;
	Song *out = &songs[*count - 1];
	char name[sizeof out->name];
	memcpy(name, out->name, sizeof name);
	*out = *s;
	memcpy(out->name, name, sizeof name);
	out->scene = -1;
}
static void eng_scan_dir(const char *dir, const char *mod, Song *songs, int *count, int cap)
{
	char root[176], path[360];
	struct dirent *e;
	// V-Slice: data\songs\<id>\<id>-chart.json + songs\<id>\Inst.ogg
	snprintf(root, sizeof root, "%sdata" PSEP "songs", dir);
	void *d = opendir(root);
	while (d && (e = readdir(d))) {
		Song s = { 0 };
		if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof s.folder - 6) continue;
		snprintf(path, sizeof path, "%s" PSEP "%s" PSEP "%s-chart.json", root, e->d_name, e->d_name);
		if (!psych_exists(path)) continue;
		snprintf(path, sizeof path, "%ssongs" PSEP "%s" PSEP "Inst.ogg", dir, e->d_name);
		if (!psych_exists(path)) continue;
		strcpy(s.folder, e->d_name);
		strcpy(s.audio, e->d_name);
		snprintf(s.chart, sizeof s.chart, "%s-chart", e->d_name);
		snprintf(s.dir, sizeof s.dir, "%s", dir);
		s.psych = 3;
		eng_add(songs, count, cap, &s, mod);
	}
	if (d) closedir(d);
	// Codename: songs\<id>\charts\<dificuldade>.json + songs\<id>\song\Inst.ogg
	snprintf(root, sizeof root, "%ssongs", dir);
	d = opendir(root);
	while (d && (e = readdir(d))) {
		static const char *const diff[] = { "hard", "normal", "easy" };
		Song s = { 0 };
		if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof s.folder) continue;
		snprintf(path, sizeof path, "%s" PSEP "%s" PSEP "song" PSEP "Inst.ogg", root, e->d_name);
		if (!psych_exists(path)) continue;
		for (int i = 0; i < 3 && !s.chart[0]; i++) {
			snprintf(path, sizeof path, "%s" PSEP "%s" PSEP "charts" PSEP "%s.json", root, e->d_name, diff[i]);
			if (psych_exists(path)) strcpy(s.chart, diff[i]);
		}
		if (!s.chart[0]) continue;
		strcpy(s.folder, e->d_name);
		strcpy(s.audio, e->d_name);
		snprintf(s.dir, sizeof s.dir, "%s", dir);
		s.psych = 4;
		eng_add(songs, count, cap, &s, mod);
	}
	if (d) closedir(d);
}
// cada pasta em mods\, e tambem mods\X\Y\ (zip extraido com pasta repetida)
static void eng_scan(const char *mods, Song *songs, int *count, int cap)
{
	struct dirent *mod, *sub;
	char dir[128], inner[128];
	void *root = opendir(mods);
	if (!root) return;
	while ((mod = readdir(root))) {
		if (mod->d_name[0] == '.' || snprintf(dir, sizeof dir, "%s" PSEP "%s" PSEP, mods, mod->d_name) >= (int)sizeof dir - 10) continue;
		const int before = *count;
		eng_scan_dir(dir, mod->d_name, songs, count, cap);
		void *d = opendir(dir);
		while (d && *count == before && (sub = readdir(d))) {
			if (sub->d_name[0] == '.' || !strcmp(sub->d_name, "data") || !strcmp(sub->d_name, "songs") || !strcmp(sub->d_name, "assets")) continue;
			if (snprintf(inner, sizeof inner, "%s%s" PSEP, dir, sub->d_name) >= (int)sizeof inner - 10) continue;
			psych_scan_base(inner, sub->d_name, songs, count, cap);
			eng_scan_dir(inner, sub->d_name, songs, count, cap);
		}
		if (d) closedir(d);
	}
	closedir(root);
}
