#include <u.h>
#include <libc.h>
#include <bio.h>
#include <ctype.h>
#include "../include/nervous.h"

static Span
span(Lexer *l, int line, int col)
{
	Span s;

	s.line = line;
	s.col = col;
	s.endline = l->line;
	s.endcol = l->col;
	return s;
}

static int
peek(Lexer *l)
{
	if(l->p >= l->n)
		return -1;
	return (uchar)l->src[l->p];
}

static int
get(Lexer *l)
{
	int c;

	c = peek(l);
	if(c < 0)
		return c;
	l->p++;
	if(c == '\n'){
		l->line++;
		l->col = 1;
	}else
		l->col++;
	return c;
}

static char *
copytext(Lexer *l, long p)
{
	char *s;
	long n;

	n = l->p - p;
	s = malloc(n+1);
	if(s == nil)
		sysfatal("out of memory");
	memmove(s, l->src+p, n);
	s[n] = 0;
	return s;
}

void
lexinit(Lexer *l, char *name, char *src, long n)
{
	memset(l, 0, sizeof *l);
	l->name = name;
	l->src = src;
	l->n = n;
	l->line = 1;
	l->col = 1;
}

void
tokenfree(Token *t)
{
	free(t->bytes);
	t->bytes = nil;
	free(t->text);
	t->text = nil;
}

static Token
tok(Lexer *l, int kind, int line, int col)
{
	Token t;

	memset(&t, 0, sizeof t);
	t.kind = kind;
	t.span = span(l, line, col);
	return t;
}

static int
idstart(int c)
{
	return c == '_' || isalpha(c);
}

static int
idchar(int c)
{
	return c == '_' || isalnum(c);
}

/*
 * Keywords shared by both syntaxes come first; the v3 process and
 * conditional forms are ordinary identifiers under the compat lexer,
 * where `self()` and `exit(reason)` were call-shaped intrinsics.
 */
static struct {
	char *name;
	int kind;
	int v3only;
} keywords[] = {
	{ "fn", Tfn, 0 },
	{ "match", Tmatch, 0 },
	{ "receive", Treceive, 0 },
	{ "after", Tafter, 0 },
	{ "and", Tand, 0 },
	{ "or", Tor, 0 },
	{ "not", Tnot, 0 },
	{ "when", Twhen, 1 },
	{ "if", Tif, 1 },
	{ "else", Telse, 1 },
	{ "spawn", Tspawn, 1 },
	{ "self", Tself, 1 },
	{ "mkref", Tmkref, 1 },
	{ "exit", Texit, 1 },
	/*
	 * D076-D078: the binary segment modifiers (signed, unsigned, big,
	 * little, binary) are deliberately NOT keywords. They are ordinary
	 * identifiers everywhere, so existing names like `big` keep working;
	 * the parser recognises them by text only in modifier position,
	 * after `/` inside `<< >>`.
	 */
};

static int
hexval(int c)
{
	if(c >= '0' && c <= '9') return c-'0';
	if(c >= 'a' && c <= 'f') return c-'a'+10;
	if(c >= 'A' && c <= 'F') return c-'A'+10;
	return -1;
}

/* A source character has the integer value of its Unicode scalar. */
static Token
character(Lexer *l, long start, int line, int col)
{
	Token t;
	Rune r;
	int c, n, hi, lo;

	c = peek(l);
	if(c <= ' ' || c == 0x7f){
		snprint(l->err, sizeof l->err, "character expected after $");
		return tok(l, Tbad, line, col);
	}
	if(c == '\\'){
		get(l);
		switch(c = get(l)){
		case 'n': r = '\n'; break;
		case 'r': r = '\r'; break;
		case 't': r = '\t'; break;
		case 's': r = ' '; break;
		case '\\': case '{': r = c; break;
		case 'x':
			hi = hexval(get(l));
			lo = hexval(get(l));
			if(hi >= 0 && lo >= 0){
				r = hi*16 + lo;
				break;
			}
			/* fall through */
		default:
			snprint(l->err, sizeof l->err, "invalid character escape");
			return tok(l, Tbad, line, col);
		}
	}else{
		if(!fullrune(l->src+l->p, l->n-l->p))
			goto badrune;
		n = chartorune(&r, l->src+l->p);
		if((r == Runeerror && n == 1) || (r >= 0xd800 && r <= 0xdfff))
			goto badrune;
		while(n-- > 0)
			get(l);
	}
	t = tok(l, Tint, line, col);
	t.ival = r;
	t.text = copytext(l, start);
	return t;
badrune:
	snprint(l->err, sizeof l->err, "invalid UTF-8 in character literal");
	return tok(l, Tbad, line, col);
}

static Token
quoted(Lexer *l, long start, int line, int col)
{
	Token t;
	int c, a, b;
	long i, n;

	for(;;){
		c = get(l);
		if(c < 0 || c == '\n' || c == '\r' || c == 0)
			break;
		if(c == '"'){
			t = tok(l,Tstring,line,col);
			t.text = copytext(l,start);
			t.bytes = malloc(l->p-start);
			if(t.bytes == nil) sysfatal("out of memory");
			for(i=1,n=0; i<l->p-start-1; i++){
				c = (uchar)t.text[i];
				if(c == '\\'){
					switch(c=t.text[++i]){
					case 'n': c='\n'; break;
					case 'r': c='\r'; break;
					case 't': c='\t'; break;
					case '\\': case '"': break;
					case 'x':
						a = hexval(t.text[i+1]);
						b = a < 0 ? -1 : hexval(t.text[i+2]);
						if(b < 0) goto badescape;
						c = a*16+b;
						i += 2;
						break;
					default:
						goto badescape;
					}
				}
				t.bytes[n++] = c;
			}
			t.ival = n;
			return t;
		}
		if(c == '\\' && (peek(l)<1 || peek(l)=='\n' || peek(l)=='\r'))
			break;
		if(c == '\\') get(l);
	}
	snprint(l->err,sizeof l->err,"unterminated string literal");
	return tok(l,Tbad,line,col);
badescape:
	tokenfree(&t);
	snprint(l->err,sizeof l->err,"invalid string escape");
	return tok(l,Tbad,line,col);
}

Token
lexnext(Lexer *l)
{
	Token t;
	long p;
	int c, i, line, col;
	uvlong v;

	for(;;){
		c = peek(l);
		if(c == ' ' || c == '\t' || c == '\r' || c == '\n'){
			get(l);
			continue;
		}
		break;
	}
	line = l->line;
	col = l->col;
	p = l->p;
	c = get(l);
	if(c < 0)
		return tok(l, Teof, line, col);
	if(c == '/' && peek(l) == '/'){
		get(l);
		p = l->p;
		while(peek(l) >= 0 && peek(l) != '\n')
			get(l);
		t = tok(l, Tcomment, line, col);
		t.text = copytext(l, p);
		return t;
	}
	if(c == '"' && !l->compat) return quoted(l,p,line,col);
	if(isdigit(c)){
		int real;
		long i;
		double d;
		char *end;

		while(isdigit(peek(l))) get(l);
		real = peek(l)=='.' && l->p+1<l->n && isdigit((uchar)l->src[l->p+1]);
		if(real){
			get(l);
			while(isdigit(peek(l))) get(l);
		}
		if(peek(l)=='e' || peek(l)=='E'){
			real = 1;
			get(l);
			if(peek(l)=='+' || peek(l)=='-') get(l);
			if(!isdigit(peek(l))){
				snprint(l->err,sizeof l->err,"missing exponent digits");
				return tok(l,Tbad,line,col);
			}
			while(isdigit(peek(l))) get(l);
		}
		if(real){
			t = tok(l,Tfloat,line,col);
			t.text = copytext(l,p);
			d = strtod(t.text,&end);
			if(*end || isInf(d,0) || isNaN(d)){
				tokenfree(&t);
				snprint(l->err,sizeof l->err,"float literal out of range");
				return tok(l,Tbad,line,col);
			}
			memmove(&t.ival,&d,sizeof d);
			return t;
		}
		v = 0;
		for(i=p; i<l->p; i++){
			c = l->src[i]-'0';
			if(v > (0x7FFFFFFFFFFFFFFFULL-c)/10){
				snprint(l->err,sizeof l->err,"integer literal overflow");
				return tok(l,Tbad,line,col);
			}
			v = 10*v+c;
		}
		t = tok(l,Tint,line,col);
		t.ival = v;
		return t;
	}
	if(idstart(c)){
		while(idchar(peek(l))) get(l);
		t = tok(l, Tident, line, col);
		t.text = copytext(l, p);
		for(i = 0; i < nelem(keywords); i++)
			if((!keywords[i].v3only || !l->compat) && strcmp(t.text, keywords[i].name) == 0){
				t.kind = keywords[i].kind;
				break;
			}
		return t;
	}
	if(c == '\''){
		p = l->p;
		if(!idstart(peek(l))){
			snprint(l->err, sizeof l->err, "atom name expected after quote");
			return tok(l, Tbad, line, col);
		}
		get(l);
		while(idchar(peek(l))) get(l);
		t = tok(l, Tatom, line, col);
		t.text = copytext(l, p);
		return t;
	}
	switch(c){
	case '$':
		if(peek(l) == '{'){ get(l); return tok(l, Ttupleopen, line, col); }
		if(!l->compat) return character(l, p, line, col);
		break;
	case '#':
		if(peek(l) == '{'){ get(l); return tok(l, Tmapopen, line, col); }
		break;
	case '<':
		/* D076: `<<` is a binary aggregate; a single `<` is a comparison. */
		if(peek(l) == '<'){ get(l); return tok(l, Tbinopen, line, col); }
		if(peek(l) == '='){ get(l); return tok(l, Tle, line, col); }
		return tok(l, Tlt, line, col);
	case '>':
		if(peek(l) == '>'){ get(l); return tok(l, Tbinclose, line, col); }
		if(peek(l) == '='){ get(l); return tok(l, Tge, line, col); }
		return tok(l, Tgt, line, col);
	case '.': if(!l->compat) return tok(l, Tdot, line, col); break;
	case '[': return tok(l, Tlbracket, line, col);
	case ']': return tok(l, Trbracket, line, col);
	case '|': return tok(l, Tbar, line, col);
	case '{': return tok(l, Tlbrace, line, col);
	case '}': return tok(l, Trbrace, line, col);
	case '(': return tok(l, Tlparen, line, col);
	case ')': return tok(l, Trparen, line, col);
	case ',': return tok(l, Tcomma, line, col);
	case ';': return tok(l, Tsemi, line, col);
	case '+': return tok(l, Tplus, line, col);
	case '-': return tok(l, Tminus, line, col);
	case '*': return tok(l, Tstar, line, col);
	case '/': return tok(l, Tslash, line, col);
	case '%': return tok(l, Tpercent, line, col);
	case ':': return tok(l, Tcolon, line, col);
	case '=':
		if(peek(l) == '>'){ get(l); return tok(l, Tarrow, line, col); }
		if(peek(l) == '='){ get(l); return tok(l, Teq, line, col); }
		return tok(l, Tassign, line, col);
	case '!':
		/* `!=` is not-equal; a lone `!` is send. `a !=b` is therefore a comparison. */
		if(peek(l) == '='){ get(l); return tok(l, Tne, line, col); }
		return tok(l, Tbang, line, col);
	}
	snprint(l->err, sizeof l->err, "invalid character 0x%02x", c);
	return tok(l, Tbad, line, col);
}

char *
tokname(int k)
{
	static char *n[] = {
		"end of file", "identifier", "atom", "integer",
		"fn", "match", "receive", "after", "if", "else", "spawn", "self", "mkref", "exit",
		"and", "or", "not", "when",
		"<<", ">>",
		"{", "}", "(", ")", ",", ";", ":", "=>", "=", "!", "==", "!=", "<", "<=", ">", ">=",
		"+", "-", "*", "/", "%", "${", "#{", "comment", ".", "string", "[", "]", "|", "float",
	};
	if(k == Tbad) return "invalid token";
	if(k < 0 || k >= nelem(n)) return "token";
	return n[k];
}
