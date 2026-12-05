--------------------------------------------------------------------------------
-- buck_coeur.vhd
-- Projet GEI1093 - Coeur de calcul du convertisseur buck (un pas = 200 ns)
--
-- Reproduit, en virgule fixe, l'algorithme du bloc Simulink
-- "Simulation_machine_electrique_SS_FPGA" :
--   1) jeu provisoire : mode = 2*gw + sw (diode du pas precedent)
--   2) V_diode = C1(mode).x + D1(mode).u
--   3) diode passante si V_diode <= 0,1 V
--   4) jeu corrige : mode = 2*gw + sw (nouvel etat de la diode)
--   5) x = A(mode).x + B(mode).u, arrondi et sature
--
-- Etats : x(0) = -iL, x(1) = vC, x(2) = ia.   Entrees : Vs (constante), e.
-- Formats : voir buck_coeffs_pkg.vhd (48 bits dont 32 apres la virgule).
--
-- Deroulement apres top_200ns (un numero = un coup d'horloge de 10 ns) :
--   0      : memorisation de gw et e, chargement des operandes de V_diode
--   1 a 5  : multiplications puis additions (chaine a 5 etages)
--   6      : test de la diode, chargement des operandes du nouvel etat
--   7 a 11 : multiplications puis additions
--   12     : arrondi, saturation, mise a jour de l'etat, impulsion "pret"
-- Le nouvel etat est disponible 14 coups d'horloge apres le top, sur les 20
-- disponibles (mesure par le banc d'essai).
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use work.buck_coeffs_pkg.all;

entity buck_coeur is
    port (
        clk       : in  std_logic;
        resetn    : in  std_logic;
        top_200ns : in  std_logic;   -- debut d'un pas (base_temps)
        gw        : in  std_logic;   -- commande de S (gen_mli) : '1' = ferme
        e         : in  t_etat;      -- f.c.e.m. du moteur [V], 32 bits apres la virgule
        x_il_neg  : out t_etat;      -- etat 0 : -iL [A]
        x_vc      : out t_etat;      -- etat 1 : vC [V]
        x_ia      : out t_etat;      -- etat 2 : ia [A]
        sw_diode  : out std_logic;   -- etat de la diode : '1' = passante
        pret      : out std_logic    -- impulsion : nouvel etat disponible
    );
end buck_coeur;

architecture rtl of buck_coeur is

    constant N_MULT : natural := 15;                  -- 3 lignes x 5 produits
    constant W_PROD : natural := W_ETAT + W_COEF;     -- 92 bits
    constant W_ACC  : natural := W_PROD + 4;          -- 96 bits (somme de 5 produits)

    subtype t_prod is signed(W_PROD - 1 downto 0);
    subtype t_acc  is signed(W_ACC - 1 downto 0);

    type t_vec_etat is array (0 to 2) of t_etat;
    type t_ops_a    is array (0 to N_MULT - 1) of t_coef;
    type t_ops_b    is array (0 to N_MULT - 1) of t_etat;
    type t_prods    is array (0 to N_MULT - 1) of t_prod;
    type t_accs     is array (0 to 2) of t_acc;

    -- Constantes exprimees au format des accumulateurs (64 bits apres la virgule)
    constant SEUIL_ACC : t_acc := shift_left(resize(SEUIL_FIXE, W_ACC), NF);
    constant DEMI      : t_acc := shift_left(to_signed(1, W_ACC), NF - 1);
    constant ETAT_MAX  : t_acc := resize(signed'('0' & (W_ETAT - 2 downto 0 => '1')), W_ACC);
    constant ETAT_MIN  : t_acc := resize(signed'('1' & (W_ETAT - 2 downto 0 => '0')), W_ACC);

    -- Registres d'etat du modele
    signal x  : t_vec_etat := (others => (others => '0'));
    signal sw : std_logic  := '0';

    -- Entrees memorisees au debut du pas
    signal gw_r : std_logic := '0';
    signal e_r  : t_etat    := (others => '0');

    -- Sequenceur
    signal etape : integer range 0 to 12 := 0;

    -- Chaine de calcul : operandes -> 3 etages de produit -> 2 etages d'addition
    signal op_a : t_ops_a := (others => (others => '0'));
    signal op_b : t_ops_b := (others => (others => '0'));
    signal p1, p2, p3 : t_prods := (others => (others => '0'));
    signal s_a, s_b, s_c : t_accs := (others => (others => '0'));
    signal acc : t_accs := (others => (others => '0'));

    -- Arrondi au plus proche puis saturation sur 48 bits
    function arrondir_saturer(a : t_acc) return t_etat is
        variable v : t_acc;
    begin
        v := shift_right(a + DEMI, NF);
        if v > ETAT_MAX then
            return ETAT_MAX(W_ETAT - 1 downto 0);
        elsif v < ETAT_MIN then
            return ETAT_MIN(W_ETAT - 1 downto 0);
        else
            return v(W_ETAT - 1 downto 0);
        end if;
    end function;

    -- Numero de mode 0..3 a partir de gw et de l'etat de la diode
    function num_mode(g, d : std_logic) return integer is
        variable m : integer range 0 to 3 := 0;
    begin
        if g = '1' then m := m + 2; end if;
        if d = '1' then m := m + 1; end if;
        return m;
    end function;

begin

    ----------------------------------------------------------------------------
    -- Chaine de calcul, toujours active : elle traite ce qu'on lui presente.
    -- Multiplieur n : ligne n/5, terme n mod 5.
    ----------------------------------------------------------------------------
    chaine : process(clk)
    begin
        if rising_edge(clk) then
            for n in 0 to N_MULT - 1 loop
                p1(n) <= op_a(n) * op_b(n);   -- etage 1 : produit
                p2(n) <= p1(n);               -- etages 2 et 3 : registres qui
                p3(n) <= p2(n);               -- laissent du temps au multiplieur
            end loop;
            for r in 0 to 2 loop
                -- etage 4 : additions deux a deux
                s_a(r) <= resize(p3(5*r),     W_ACC) + resize(p3(5*r + 1), W_ACC);
                s_b(r) <= resize(p3(5*r + 2), W_ACC) + resize(p3(5*r + 3), W_ACC);
                s_c(r) <= resize(p3(5*r + 4), W_ACC);
                -- etage 5 : somme finale de la ligne
                acc(r) <= s_a(r) + s_b(r) + s_c(r);
            end loop;
        end if;
    end process;

    ----------------------------------------------------------------------------
    -- Sequenceur : choisit les operandes et range les resultats
    ----------------------------------------------------------------------------
    sequenceur : process(clk)
        variable mode : integer range 0 to 3;
        variable d    : std_logic;
    begin
        if rising_edge(clk) then
            if resetn = '0' then
                x     <= (others => (others => '0'));
                sw    <= '0';
                gw_r  <= '0';
                e_r   <= (others => '0');
                etape <= 0;
                pret  <= '0';
            else
                pret <= '0';

                case etape is

                    when 0 =>
                        if top_200ns = '1' then
                            -- Memorisation des entrees pour tout le pas
                            gw_r <= gw;
                            e_r  <= e;
                            -- Operandes de V_diode, jeu provisoire
                            mode := num_mode(gw, sw);
                            for j in 0 to 2 loop
                                op_a(j) <= MAT_C1(mode, j);
                                op_b(j) <= x(j);
                            end loop;
                            op_a(3) <= MAT_D1(mode, 0);  op_b(3) <= VS_FIXE;
                            op_a(4) <= MAT_D1(mode, 1);  op_b(4) <= e;
                            etape <= 1;
                        end if;

                    when 6 =>
                        -- acc(0) contient V_diode : test de la diode
                        if acc(0) <= SEUIL_ACC then
                            d := '1';
                        else
                            d := '0';
                        end if;
                        sw <= d;
                        -- Operandes du nouvel etat, jeu corrige
                        mode := num_mode(gw_r, d);
                        for i in 0 to 2 loop
                            for j in 0 to 2 loop
                                op_a(5*i + j) <= MAT_A(mode, i, j);
                                op_b(5*i + j) <= x(j);
                            end loop;
                            op_a(5*i + 3) <= MAT_B(mode, i, 0);  op_b(5*i + 3) <= VS_FIXE;
                            op_a(5*i + 4) <= MAT_B(mode, i, 1);  op_b(5*i + 4) <= e_r;
                        end loop;
                        etape <= 7;

                    when 12 =>
                        -- acc(i) contient la ligne i du nouvel etat
                        for i in 0 to 2 loop
                            x(i) <= arrondir_saturer(acc(i));
                        end loop;
                        pret  <= '1';
                        etape <= 0;

                    when others =>
                        etape <= etape + 1;   -- attente de la chaine de calcul

                end case;
            end if;
        end if;
    end process;

    x_il_neg <= x(0);
    x_vc     <= x(1);
    x_ia     <= x(2);
    sw_diode <= sw;

end rtl;
