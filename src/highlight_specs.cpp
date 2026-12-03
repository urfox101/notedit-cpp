// Language lexer specifications (keyword tables and lexical flags).
// All keyword lists below were written for this project.

#include "highlight_internal.hpp"

#include <deque>
#include <map>
#include <string>

namespace notedit::highlight::detail {

namespace {

void split_words(const char* list, std::unordered_set<std::string_view>& out) {
    std::string_view s(list);
    std::size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ') {
            ++i;
        }
        const std::size_t start = i;
        while (i < s.size() && s[i] != ' ') {
            ++i;
        }
        if (i > start) {
            out.insert(s.substr(start, i - start));
        }
    }
}

constexpr std::uint64_t kCLike = F_DQ | F_SQ;

struct Registry {
    std::deque<Spec> specs;
    std::map<std::string, const Spec*, std::less<>> by_id;

    Spec& add(std::string_view id) {
        Spec& s = specs.emplace_back();
        s.id = id;
        return s;
    }
    void finish() {
        for (Spec& s : specs) {
            split_words(s.kw, s.kws);
            split_words(s.ty, s.tys);
            split_words(s.defkw, s.defs);
            split_words(s.clskw, s.clss);
            by_id.emplace(std::string(s.id), &s);
        }
    }
};

void cstyle(Spec& s) {
    s.lc0 = "//";
    s.bo0 = "/*";
    s.bc0 = "*/";
}

Registry build() {
    Registry r;

    {
        Spec& s = r.add("c");
        cstyle(s);
        s.flags = F_DQ | F_SQ_CHAR | F_PP | F_DIGITSEP;
        s.kw = "auto break case const continue default do else enum extern for goto if inline "
               "register restrict return sizeof static struct switch typedef union volatile while "
               "_Alignas _Alignof _Atomic _Generic _Noreturn _Static_assert _Thread_local NULL "
               "true false";
        s.ty = "char double float int long short signed unsigned void bool _Bool _Complex size_t "
               "ssize_t ptrdiff_t intptr_t uintptr_t int8_t int16_t int32_t int64_t uint8_t "
               "uint16_t uint32_t uint64_t wchar_t FILE";
        s.clskw = "struct union enum";
    }
    {
        Spec& s = r.add("cpp");
        cstyle(s);
        s.flags = F_DQ | F_SQ_CHAR | F_PP | F_CPP_RAW | F_DIGITSEP;
        s.kw = "alignas alignof and and_eq asm auto bitand bitor break case catch class compl "
               "concept const consteval constexpr constinit const_cast continue co_await "
               "co_return co_yield decltype default delete do dynamic_cast else enum explicit "
               "export extern false final for friend goto if inline mutable namespace new "
               "noexcept not not_eq nullptr operator or or_eq override private protected public "
               "register reinterpret_cast requires return sizeof static static_assert "
               "static_cast struct switch template this thread_local throw true try typedef "
               "typeid typename union using virtual volatile while xor xor_eq";
        s.ty = "bool char char8_t char16_t char32_t double float int long short signed unsigned "
               "void wchar_t size_t ssize_t ptrdiff_t intptr_t uintptr_t int8_t int16_t int32_t "
               "int64_t uint8_t uint16_t uint32_t uint64_t string string_view vector map set "
               "unique_ptr shared_ptr optional";
        s.clskw = "class struct union enum namespace concept";
    }
    {
        Spec& s = r.add("objc");
        cstyle(s);
        s.flags = F_DQ | F_SQ_CHAR | F_PP | F_AT_KW | F_DIGITSEP;
        s.kw = "auto break case const continue default do else enum extern for goto if inline "
               "return sizeof static struct switch typedef union volatile while self super nil "
               "Nil YES NO true false id in out inout bycopy byref oneway BOOL SEL IMP class "
               "interface implementation protocol end property synthesize dynamic selector "
               "autoreleasepool try catch finally throw nonatomic strong weak copy assign "
               "readonly readwrite atomic public private protected package";
        s.ty = "char double float int long short signed unsigned void bool NSString NSArray "
               "NSDictionary NSObject NSInteger NSUInteger CGFloat instancetype";
        s.clskw = "interface implementation protocol class";
    }
    {
        Spec& s = r.add("csharp");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_PP | F_CS_VERB | F_TRIPLE_DQ | F_AT_ANNOT | F_DIGITSEP;
        s.kw = "abstract as base break case catch checked class const continue default delegate "
               "do else enum event explicit extern false finally fixed for foreach goto if "
               "implicit in interface internal is lock namespace new null operator out override "
               "params private protected public readonly ref return sealed sizeof stackalloc "
               "static struct switch this throw true try typeof unchecked unsafe using virtual "
               "volatile while async await var yield record init required where when with get set "
               "partial global";
        s.ty = "bool byte char decimal double dynamic float int long nint nuint object sbyte "
               "short string uint ulong ushort void String Object List Dictionary Task Int32 "
               "Int64 Boolean";
        s.clskw = "class struct interface enum record namespace";
    }
    {
        Spec& s = r.add("java");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_TRIPLE_DQ | F_AT_ANNOT;
        s.kw = "abstract assert break case catch class const continue default do else enum "
               "extends false final finally for goto if implements import instanceof interface "
               "native new null package private protected public return static strictfp super "
               "switch synchronized this throw throws transient true try var volatile while "
               "record sealed permits yield module";
        s.ty = "boolean byte char double float int long short void String Object Integer Long "
               "Double Boolean List Map Set";
        s.clskw = "class interface enum record";
    }
    {
        Spec& s = r.add("kotlin");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_TRIPLE_DQ | F_AT_ANNOT | F_NEST | F_BT_STR;
        s.kw = "as break class continue do else false for fun if in interface is null object "
               "package return super this throw true try typealias typeof val var when while by "
               "catch constructor delegate dynamic field file finally get import init param "
               "property receiver set setparam where abstract actual annotation companion const "
               "crossinline data enum expect external final infix inline inner internal lateinit "
               "noinline open operator out override private protected public reified sealed "
               "suspend tailrec vararg";
        s.ty = "Any Boolean Byte Char Double Float Int Long Nothing Short String Unit List Map "
               "Set Array";
        s.defkw = "fun";
        s.clskw = "class interface object";
    }
    {
        Spec& s = r.add("scala");
        cstyle(s);
        s.flags = F_DQ | F_SQ_CHAR | F_TRIPLE_DQ | F_AT_ANNOT | F_NEST | F_BT_STR;
        s.kw = "abstract case catch class def do else enum export extends false final finally "
               "for forSome given if implicit import lazy match new null object override package "
               "private protected return sealed super then this throw trait try true type val var "
               "while with yield using opaque inline transparent";
        s.ty = "Any AnyRef AnyVal Boolean Byte Char Double Float Int Long Nothing Short String "
               "Unit List Map Set Option Seq";
        s.defkw = "def";
        s.clskw = "class object trait enum";
    }
    {
        Spec& s = r.add("swift");
        cstyle(s);
        s.flags = F_DQ | F_TRIPLE_DQ | F_NEST | F_PP | F_AT_ANNOT | F_BT_STR;
        s.kw = "actor any as associatedtype async await break case catch class continue default "
               "defer deinit do else enum extension fallthrough false fileprivate for func guard "
               "if import in indirect init inout internal is let nil open operator override "
               "precedencegroup private protocol public repeat rethrows return self Self static "
               "struct subscript super switch throw throws true try typealias var where while "
               "willSet didSet get set lazy mutating nonmutating weak unowned final convenience "
               "required";
        s.ty = "Int Int8 Int16 Int32 Int64 UInt UInt8 UInt16 UInt32 UInt64 Float Double Bool "
               "String Character Array Dictionary Set Optional Any AnyObject Void";
        s.defkw = "func";
        s.clskw = "class struct enum protocol extension actor";
    }
    {
        Spec& s = r.add("dart");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_TRIPLE_DQ | F_TRIPLE_SQ | F_NEST | F_AT_ANNOT;
        s.kw = "abstract as assert async await break case catch class const continue covariant "
               "default deferred do dynamic else enum export extends extension external factory "
               "false final finally for Function get hide if implements import in interface is "
               "late library mixin new null on operator part required rethrow return set show "
               "static super switch sync this throw true try typedef var while with yield";
        s.ty = "bool double int num String List Map Set void Object Future Stream dynamic "
               "Iterable";
        s.clskw = "class mixin enum extension";
    }
    {
        Spec& s = r.add("go");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_BT_RAW;
        s.kw = "break case chan const continue default defer else fallthrough for func go goto "
               "if import interface map package range return select struct switch type var nil "
               "true false iota";
        s.ty = "bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 "
               "rune string uint uint8 uint16 uint32 uint64 uintptr any comparable";
        s.defkw = "func";
        s.clskw = "type";
    }
    {
        Spec& s = r.add("rust");
        cstyle(s);
        s.flags = F_DQ | F_SQ_CHAR | F_NEST | F_RUST_RAW | F_RUST_ATTR;
        s.kw = "as async await break const continue crate dyn else enum extern false for if impl "
               "in let loop macro_rules match mod move mut pub ref return self Self static struct "
               "super trait true type unsafe use where while union box yield try abstract become "
               "do final override priv typeof unsized virtual";
        s.ty = "bool char f32 f64 i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize str "
               "String Vec Option Result Box Rc Arc HashMap HashSet BTreeMap";
        s.defkw = "fn";
        s.clskw = "struct enum trait mod type union";
    }
    {
        Spec& s = r.add("javascript");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_TEMPLATE | F_DOLLAR_IDENT | F_REGEX | F_AT_ANNOT;
        s.kw = "async await break case catch class const continue debugger default delete do "
               "else export extends false finally for from function get if import in instanceof "
               "let new null of return set static super switch this throw true try typeof "
               "undefined var void while with yield as";
        s.ty = "Array Boolean Date Error Function JSON Map Math Number Object Promise Proxy "
               "RegExp Set String Symbol WeakMap WeakSet BigInt console window document";
        s.defkw = "function";
        s.clskw = "class";
    }
    {
        Spec& s = r.add("typescript");
        cstyle(s);
        s.flags = F_DQ | F_SQ | F_TEMPLATE | F_DOLLAR_IDENT | F_REGEX | F_AT_ANNOT;
        s.kw = "abstract as async await break case catch class const continue debugger declare "
               "default delete do else enum export extends false finally for from function get "
               "if implements import in infer instanceof interface is keyof let namespace new "
               "null of override private protected public readonly return satisfies set static "
               "super switch this throw true try type typeof undefined unique var void while "
               "with yield module require";
        s.ty = "any bigint boolean never number object string symbol unknown void Array Date "
               "Error Map Partial Pick Promise Readonly Record Set Omit";
        s.defkw = "function";
        s.clskw = "class interface enum type namespace";
    }
    {
        Spec& s = r.add("php");
        s.lc0 = "//";
        s.lc1 = "#";
        s.bo0 = "/*";
        s.bc0 = "*/";
        s.flags = F_DQ | F_SQ | F_VAR_DOLLAR | F_HEREDOC | F_ICASE | F_BT_STR;
        s.kw = "abstract and array as break callable case catch class clone const continue "
               "declare default die do echo else elseif empty enddeclare endfor endforeach endif "
               "endswitch endwhile enum eval exit extends final finally fn for foreach function "
               "global goto if implements include include_once instanceof insteadof interface "
               "isset list match namespace new null or print private protected public readonly "
               "require require_once return static switch throw trait true false try unset use "
               "var while xor yield";
        s.ty = "bool boolean int integer float double string object mixed void iterable never "
               "self parent";
        s.defkw = "function";
        s.clskw = "class interface trait enum";
    }
    {
        Spec& s = r.add("python");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_TRIPLE_DQ | F_TRIPLE_SQ | F_AT_ANNOT | F_SHEBANG;
        s.kw = "and as assert async await break case class continue def del elif else except "
               "False finally for from global if import in is lambda match None nonlocal not or "
               "pass raise return True try type while with yield self cls";
        s.ty = "int float str bool list dict set tuple bytes bytearray object complex frozenset "
               "range type Exception ValueError TypeError KeyError";
        s.defkw = "def";
        s.clskw = "class";
    }
    {
        Spec& s = r.add("ruby");
        s.lc0 = "#";
        s.lbo = "=begin";
        s.lbc = "=end";
        s.flags = F_DQ | F_SQ | F_BT_STR | F_AT_VAR | F_VAR_DOLLAR | F_HEREDOC | F_SHEBANG;
        s.kw = "BEGIN END alias and begin break case class def defined? do else elsif end ensure "
               "false for if in module next nil not or redo rescue retry return self super then "
               "true undef unless until when while yield require require_relative include extend "
               "attr_accessor attr_reader attr_writer private protected public lambda proc raise "
               "puts print loop";
        s.ty = "String Integer Float Array Hash Symbol Object Class Module Proc Range Regexp "
               "Struct Comparable Enumerable Kernel";
        s.defkw = "def";
        s.clskw = "class module";
    }
    {
        Spec& s = r.add("perl");
        s.lc0 = "#";
        s.lbo = "=";
        s.lbc = "=cut";
        s.flags = F_DQ | F_SQ | F_BT_STR | F_VAR_DOLLAR | F_AT_VAR | F_PERCENT_VAR | F_HEREDOC |
                  F_POD | F_SHEBANG;
        s.kw = "and bless break caller chomp chop close continue defined delete die do each else "
               "elsif eq eval exists exit for foreach ge goto grep gt if import join keys last lc "
               "lcfirst le local lt map my ne next no not open or our package pop pos print printf "
               "push qw qq qr qx redo ref require return reverse scalar shift sort splice split "
               "sprintf sub tr uc ucfirst undef unless unlink until use values wantarray warn "
               "while xor";
        s.defkw = "sub";
        s.clskw = "package";
    }
    {
        Spec& s = r.add("lua");
        s.lc0 = "--";
        s.flags = F_DQ | F_SQ | F_LONG_BRACKET;
        s.kw = "and break do else elseif end false for function goto if in local nil not or "
               "repeat return then true until while self require";
        s.ty = "string table math io os coroutine debug utf8 bit32 print pairs ipairs type "
               "tostring tonumber setmetatable getmetatable";
        s.defkw = "function";
    }
    {
        Spec& s = r.add("tcl");
        s.lc0 = "#";
        s.flags = F_DQ | F_VAR_DOLLAR;
        s.kw = "after append array bgerror binary break case catch cd clock close concat continue "
               "else elseif encoding eof error eval exec exit expr fblocked fconfigure fcopy "
               "file fileevent flush for foreach format gets glob global history if incr info "
               "interp join lappend lindex linsert list llength load lrange lreplace lsearch "
               "lsort namespace open package pid proc puts pwd read regexp regsub rename return "
               "scan seek set socket source split string subst switch tell time trace unknown "
               "unset update uplevel upvar variable vwait while";
        s.defkw = "proc";
        s.clskw = "namespace";
    }
    {
        Spec& s = r.add("r");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_BT_STR;
        s.kw = "if else repeat while function for in next break TRUE FALSE NULL Inf NaN NA "
               "NA_integer_ NA_real_ NA_character_ library require return switch";
        s.ty = "character numeric integer logical complex list vector matrix data.frame factor";
        s.defkw = "function";
    }
    {
        Spec& s = r.add("shell");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_BT_STR | F_VAR_DOLLAR | F_HEREDOC | F_SHEBANG;
        s.esc = '\\';
        s.kw = "if then else elif fi case esac for select while until do done in function time "
               "coproc return exit break continue source alias unalias export local readonly "
               "declare typeset set unset shift trap eval exec echo printf read cd pwd test "
               "true false";
        s.defkw = "function";
    }
    {
        Spec& s = r.add("powershell");
        s.lc0 = "#";
        s.bo0 = "<#";
        s.bc0 = "#>";
        s.esc = '`';
        s.flags = F_DQ | F_SQ | F_ICASE | F_VAR_DOLLAR | F_PS | F_DASH_IDENT;
        s.kw = "begin break catch class continue data do dynamicparam else elseif end enum exit "
               "filter finally for foreach from function if in param process return switch throw "
               "trap try until using var while workflow parallel sequence inlinescript hidden "
               "static default";
        s.ty = "string int bool double float long byte char array hashtable object datetime "
               "void switch pscustomobject";
        s.defkw = "function filter workflow";
        s.clskw = "class enum";
    }
    {
        Spec& s = r.add("batch");
        s.flags = F_DQ | F_BATCH | F_ICASE;
        s.esc = 0;
        s.kw = "if else for in do goto call exit set setlocal endlocal echo pause shift start "
               "cd chdir cls copy del dir md mkdir move rd rmdir ren rename type title color "
               "mode path prompt ver verify vol not exist defined errorlevel equ neq lss leq gtr "
               "geq enabledelayedexpansion enableextensions";
        s.ty = "nul con prn aux com1 lpt1";
    }
    {
        Spec& s = r.add("sql");
        s.lc0 = "--";
        s.bo0 = "/*";
        s.bc0 = "*/";
        s.esc = 0;
        s.flags = F_SQ | F_DQ | F_BT_STR | F_ICASE | F_AT_VAR;
        s.kw = "add all alter and any as asc authorization backup begin between break by case "
               "check close clustered coalesce column commit constraint create cross cursor "
               "database declare default delete desc distinct drop else end except exec execute "
               "exists fetch foreign from full function go grant group having identity if in "
               "index inner insert intersect into is join key left like limit merge not null "
               "offset on open or order outer over primary procedure references replace return "
               "revoke right rollback rowcount schema select set table temp temporary then "
               "top trigger truncate union unique update use values view when where while with "
               "pragma explain analyze begin transaction";
        s.ty = "bigint binary bit blob bool boolean char date datetime decimal double float int "
               "integer json money nchar number numeric nvarchar real serial smallint text time "
               "timestamp tinyint uuid varbinary varchar varchar2 xml";
        s.clskw = "table view procedure function trigger index schema database";
    }
    {
        Spec& s = r.add("pascal");
        s.lc0 = "//";
        s.bo0 = "{";
        s.bc0 = "}";
        s.bo1 = "(*";
        s.bc1 = "*)";
        s.esc = 0;
        s.flags = F_SQ | F_ICASE | F_PASCAL | F_PASCAL_HEX;
        s.kw = "and array as asm begin case class const constructor destructor div do downto "
               "else end except exports file finalization finally for function goto if "
               "implementation in inherited initialization inline interface is label library mod "
               "nil not object of on or packed procedure program property raise record repeat "
               "resourcestring set shl shr then threadvar to try type unit until uses var while "
               "with xor private protected public published override virtual abstract overload "
               "forward external";
        s.ty = "boolean byte char cardinal double extended integer int64 longint pointer real "
               "shortint single smallint string word widestring variant tobject exception";
        s.defkw = "procedure function constructor destructor";
        s.clskw = "unit program library";
    }
    {
        Spec& s = r.add("inno");
        s.lc0 = "//";
        s.bo0 = "{";
        s.bc0 = "}";
        s.bo1 = "(*";
        s.bc1 = "*)";
        s.esc = 0;
        s.flags = F_SQ | F_DQ | F_ICASE | F_PASCAL | F_PASCAL_HEX | F_LS_SEMI | F_LS_SECTION | F_PP;
        s.kw = "and array begin case const div do downto else end except finally for function "
               "if in mod not of or procedure program record repeat shl shr then to try type "
               "until var while xor external forward nil true false";
        s.ty = "boolean byte char integer longint string word cardinal int64 extended";
        s.defkw = "procedure function";
    }
    {
        Spec& s = r.add("vb");
        s.lc0 = "'";
        s.esc = 0;
        s.flags = F_DQ | F_ICASE | F_PP;
        s.kw = "addhandler addressof alias and andalso as byref byval call case catch class const "
               "continue declare default delegate dim directcast do each else elseif end endif "
               "enum erase error event exit false finally for friend function get gettype global "
               "gosub goto handles if implements imports in inherits interface is isnot let lib "
               "like loop me mod module mustinherit mustoverride mybase myclass namespace narrowing "
               "new next not nothing notinheritable notoverridable of on operator option optional "
               "or orelse overloads overridable overrides paramarray partial private property "
               "protected public raiseevent readonly redim rem removehandler resume return select "
               "set shadows shared static step stop structure sub synclock then throw to true try "
               "trycast typeof until using wend when while with withevents writeonly xor";
        s.ty = "boolean byte char date decimal double integer long object sbyte short single "
               "string uinteger ulong ushort variant";
        s.defkw = "sub function";
        s.clskw = "class module structure interface enum namespace";
    }
    {
        Spec& s = r.add("fortran");
        s.lc0 = "!";
        s.esc = 0;
        s.flags = F_SQ | F_DQ | F_ICASE;
        s.kw = "allocatable allocate assign associate backspace block call case close common "
               "contains continue cycle data deallocate default do else elseif elsewhere end "
               "endif enddo endfile entry equivalence exit external forall format function goto "
               "if implicit import include inquire intent interface intrinsic module namelist "
               "nullify only open operator optional parameter pause pointer print private program "
               "public pure read recursive result return rewind save select sequence stop "
               "subroutine target then type use where while write elemental abstract class "
               "procedure submodule";
        s.ty = "character complex double integer logical precision real";
        s.defkw = "subroutine function program";
        s.clskw = "module type";
    }
    {
        Spec& s = r.add("asm");
        s.lc0 = ";";
        s.esc = 0;
        s.flags = F_SQ | F_DQ | F_ICASE | F_DOT_DIRECTIVE;
        s.kw = "mov movzx movsx lea push pop call ret jmp je jne jz jnz jg jge jl jle ja jae jb "
               "jbe cmp test add sub mul imul div idiv inc dec neg not and or xor shl shr sar sal "
               "rol ror nop int syscall leave enter loop rep movs stos lodsb stosb cld std "
               "cmov xchg bt bts btr sete setne cdq cqo fld fstp fadd fmul vmovdqa paddd "
                "section segment global extern db dw dd dq resb resw resd resq equ times proc "
               "endp macro endm include align org bits default rel use16 use32 use64 "
               "byte word dword qword ptr offset";
        s.ty = "eax ebx ecx edx esi edi esp ebp rax rbx rcx rdx rsi rdi rsp rbp r8 r9 r10 r11 "
               "r12 r13 r14 r15 ax bx cx dx si di sp bp al ah bl bh cl ch dl dh cs ds es fs gs ss "
               "xmm0 xmm1 xmm2 xmm3 ymm0 ymm1 st0 cr0 eip rip";
    }
    {
        Spec& s = r.add("haskell");
        s.lc0 = "--";
        s.bo0 = "{-";
        s.bc0 = "-}";
        s.esc = '\\';
        s.flags = F_DQ | F_SQ_CHAR | F_NEST | F_PRIME_IDENT | F_CAP_TYPE | F_HASKELL;
        s.kw = "case class data default deriving do else family forall foreign if import in "
               "infix infixl infixr instance let module newtype of qualified then type where "
               "mdo proc rec as hiding";
        s.ty = "Int Integer Float Double Bool Char String Maybe Either IO Ordering Word";
        s.clskw = "data newtype class type module";
    }
    {
        Spec& s = r.add("lisp");
        s.lc0 = ";";
        s.bo0 = "#|";
        s.bc0 = "|#";
        s.flags = F_DQ | F_NEST | F_DASH_IDENT;
        s.kw = "defun defmacro defvar defparameter defconstant defstruct defclass defmethod "
               "defgeneric define define-syntax lambda let let* letrec if cond case when unless "
               "do dolist dotimes loop progn setq setf set! quote quasiquote begin and or not "
               "nil t else import require provide in-package declare";
        s.defkw = "defun defmacro define defmethod defgeneric";
    }
    {
        Spec& s = r.add("cmake");
        s.lc0 = "#";
        s.flags = F_DQ | F_DQ_MULTI | F_ICASE | F_LONG_BRACKET | F_VAR_DOLLAR;
        s.kw = "if else elseif endif foreach endforeach while endwhile function endfunction "
               "macro endmacro return break continue set unset option include project "
               "add_executable add_library add_subdirectory add_custom_target add_custom_command "
               "add_definitions add_compile_options add_test target_link_libraries "
               "target_include_directories target_compile_definitions target_compile_options "
               "target_sources find_package find_library find_path find_program install message "
               "file string list math configure_file cmake_minimum_required cmake_policy "
               "enable_language enable_testing include_directories link_directories "
               "set_target_properties set_property get_property define_property "
               "execute_process fetchcontent_declare fetchcontent_makeavailable "
               "fetchcontent_populate try_compile try_run";
        s.ty = "true false on off yes no not and or strequal equal matches defined exists public "
               "private interface static shared object required components version_less "
               "version_greater less greater";
        s.defkw = "function macro";
    }
    {
        Spec& s = r.add("makefile");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_MAKE | F_MAKE_VAR | F_VAR_DOLLAR;
        s.kw = "ifeq ifneq ifdef ifndef else endif include sinclude -include define endef export "
               "unexport override vpath private undefine";
        s.ty = "subst patsubst strip findstring filter filter-out sort word wordlist words "
               "firstword lastword dir notdir suffix basename addsuffix addprefix join wildcard "
               "realpath abspath if or and foreach call value eval origin flavor shell error "
               "warning info";
    }
    {
        Spec& s = r.add("dockerfile");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_ICASE | F_VAR_DOLLAR;
        s.kw = "from run cmd label maintainer expose env add copy entrypoint volume user workdir "
               "arg onbuild stopsignal healthcheck shell as";
    }
    {
        Spec& s = r.add("css");
        s.bo0 = "/*";
        s.bc0 = "*/";
        s.flags = F_DQ | F_SQ | F_CSS | F_DASH_IDENT;
        s.kw = "important inherit initial unset none auto";
        s.ty = "";
    }
    {
        Spec& s = r.add("json");
        cstyle(s);
        s.flags = F_DQ | F_JSON_KEY;
        s.kw = "true false null";
    }
    {
        Spec& s = r.add("yaml");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_YAML | F_DASH_IDENT;
        s.kw = "true false null yes no on off True False Null Yes No On Off TRUE FALSE NULL ~";
    }
    {
        Spec& s = r.add("toml");
        s.lc0 = "#";
        s.flags = F_DQ | F_SQ | F_TRIPLE_DQ | F_TRIPLE_SQ | F_LS_SECTION | F_KV | F_DASH_IDENT;
        s.kw = "true false inf nan";
    }
    {
        Spec& s = r.add("latex");
        s.lc0 = "%";
        s.flags = F_LATEX;
        s.esc = 0;
    }
    {
        Spec& s = r.add("ini");
        s.family = Family::Config;
        s.lc0 = ";";
        s.lc1 = "#";
    }
    {
        Spec& s = r.add("properties");
        s.family = Family::Config;
        s.lc0 = "#";
        s.lc1 = "!";
    }
    {
        Spec& s = r.add("registry");
        s.family = Family::Config;
        s.lc0 = ";";
    }
    {
        Spec& s = r.add("markdown");
        s.family = Family::Markdown;
    }
    {
        Spec& s = r.add("diff");
        s.family = Family::Diff;
    }
    {
        Spec& s = r.add("xml");
        s.family = Family::Markup;
    }
    {
        Spec& s = r.add("html");
        s.family = Family::Markup;
        s.html = true;
    }

    r.finish();
    return r;
}

} // namespace

const Spec* spec_for(std::string_view lang) {
    static const Registry kReg = build();
    static const std::map<std::string, std::string, std::less<>> kAlias = {
        {"cs", "csharp"},     {"c#", "csharp"},      {"c++", "cpp"},      {"js", "javascript"},
        {"ts", "typescript"}, {"sh", "shell"},       {"bash", "shell"},   {"yml", "yaml"},
        {"md", "markdown"},   {"ps1", "powershell"}, {"py", "python"},    {"rs", "rust"},
        {"htm", "html"},      {"bat", "batch"},      {"cmd", "batch"},    {"golang", "go"},
        {"vbs", "vb"},        {"rb", "ruby"},        {"objective-c", "objc"},
        {"docker", "dockerfile"}, {"make", "makefile"}, {"tex", "latex"}, {"hs", "haskell"},
        {"kt", "kotlin"},     {"pl", "perl"},
    };
    auto it = kReg.by_id.find(lang);
    if (it != kReg.by_id.end()) {
        return it->second;
    }
    const auto a = kAlias.find(lang);
    if (a != kAlias.end()) {
        it = kReg.by_id.find(a->second);
        if (it != kReg.by_id.end()) {
            return it->second;
        }
    }
    return nullptr;
}

} // namespace notedit::highlight::detail
