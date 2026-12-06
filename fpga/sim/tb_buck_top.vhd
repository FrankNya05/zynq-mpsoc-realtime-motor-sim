--------------------------------------------------------------------------------
-- tb_buck_top.vhd
-- Banc d'essai de l'assemblage buck_top (base_temps + gen_mli + buck_coeur).
-- Compare AU BIT PRES avec vecteurs_top.txt (genere par vecteurs_assemblage.py).
-- Chaque ligne = un pas de 200 ns :  rapport_in  e  gw  x1  x2  x3  sw
-- Ici le banc d'essai ne fournit que le rapport cyclique demande et e :
-- les tops et la commande gw sont fabriques par le FPGA lui-meme.
-- On verifie : gw a chaque pas, l'etat et la diode apres chaque pas, la
-- periode des tops de 10 us et de 50 us.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use STD.TEXTIO.ALL;
use work.buck_coeffs_pkg.all;

entity tb_buck_top is
    generic (
        FICHIER : string := "C:/PROJET_GEI1093/FPGA_buck/vecteurs_top.txt"
    );
end tb_buck_top;

architecture sim of tb_buck_top is

    constant T_CLK : time := 10 ns;

    signal clk        : std_logic := '0';
    signal resetn     : std_logic := '0';
    signal rapport_in : unsigned(7 downto 0) := (others => '0');
    signal e          : t_etat := (others => '0');
    signal x_il_neg, x_vc, x_ia : t_etat;
    signal sw_diode, gw, pret   : std_logic;
    signal rapport    : unsigned(7 downto 0);
    signal top_200ns, top_10us, top_mli : std_logic;
    signal fini       : boolean := false;

    -- Contenu d'une ligne du fichier
    type t_ligne is record
        rapport : bit_vector(7 downto 0);
        e       : bit_vector(W_ETAT - 1 downto 0);
        gw      : bit_vector(0 downto 0);
        x1      : bit_vector(W_ETAT - 1 downto 0);
        x2      : bit_vector(W_ETAT - 1 downto 0);
        x3      : bit_vector(W_ETAT - 1 downto 0);
        sw      : bit_vector(0 downto 0);
    end record;

begin

    dut : entity work.buck_top
        port map (clk => clk, resetn => resetn, rapport_in => rapport_in, e => e,
                  x_il_neg => x_il_neg, x_vc => x_vc, x_ia => x_ia,
                  sw_diode => sw_diode, gw => gw, rapport => rapport, pret => pret,
                  top_200ns => top_200ns, top_10us => top_10us, top_mli => top_mli);

    horloge : process
    begin
        while not fini loop
            clk <= '0'; wait for T_CLK / 2;
            clk <= '1'; wait for T_CLK / 2;
        end loop;
        wait;
    end process;

    -- Verification de la periode des tops de 10 us et de 50 us
    tops : process
        variable t_10, t_mli : time := 0 ns;
        variable n_10, n_mli : natural := 0;
    begin
        wait until rising_edge(clk);
        if top_10us = '1' then
            assert n_10 = 0 or (now - t_10) = 10 us
                report "Periode top_10us incorrecte : " & time'image(now - t_10) severity error;
            t_10 := now;  n_10 := n_10 + 1;
        end if;
        if top_mli = '1' then
            assert n_mli = 0 or (now - t_mli) = 50 us
                report "Periode top_mli incorrecte : " & time'image(now - t_mli) severity error;
            t_mli := now;  n_mli := n_mli + 1;
        end if;
    end process;

    essai : process
        file f           : text open read_mode is FICHIER;
        variable l       : line;
        variable cour    : t_ligne;      -- ligne du pas en cours
        variable suiv    : t_ligne;      -- ligne du pas suivant
        variable reste   : boolean;      -- il reste une ligne suivante
        variable ok      : boolean;
        variable n_pas   : natural := 0;
        variable err_gw  : natural := 0;
        variable err_x   : natural := 0;

        procedure lire(variable v : out t_ligne) is
        begin
            readline(f, l);
            read(l, v.rapport, ok); assert ok report "Lecture rapport impossible" severity failure;
            read(l, v.e,       ok); assert ok report "Lecture e impossible"       severity failure;
            read(l, v.gw,      ok); assert ok report "Lecture gw impossible"      severity failure;
            read(l, v.x1,      ok); assert ok report "Lecture x1 impossible"      severity failure;
            read(l, v.x2,      ok); assert ok report "Lecture x2 impossible"      severity failure;
            read(l, v.x3,      ok); assert ok report "Lecture x3 impossible"      severity failure;
            read(l, v.sw,      ok); assert ok report "Lecture sw impossible"      severity failure;
        end procedure;
    begin
        -- Entrees du premier pas, presentees avant la fin du reset
        lire(cour);
        rapport_in <= unsigned(to_stdlogicvector(cour.rapport));
        e          <= signed(to_stdlogicvector(cour.e));
        resetn <= '0';
        wait for 100 ns;
        wait until rising_edge(clk);
        resetn <= '1';

        loop
            -- Attendre le top du pas en cours : le coeur lit gw et e a ce front
            wait until rising_edge(clk) and top_200ns = '1';
            if gw /= to_stdulogic(cour.gw(0)) then
                err_gw := err_gw + 1;
                if err_gw <= 5 then
                    report "Pas " & integer'image(n_pas) & " : gw obtenu " & std_logic'image(gw)
                         & ", attendu " & bit'image(cour.gw(0)) severity error;
                end if;
            end if;

            -- Presenter tout de suite les entrees du pas suivant (19 coups d'avance)
            reste := not endfile(f);
            if reste then
                lire(suiv);
                rapport_in <= unsigned(to_stdlogicvector(suiv.rapport));
                e          <= signed(to_stdlogicvector(suiv.e));
            end if;

            -- Attendre la fin du calcul et comparer
            wait until rising_edge(clk) and pret = '1';
            if x_il_neg /= signed(to_stdlogicvector(cour.x1)) or
               x_vc     /= signed(to_stdlogicvector(cour.x2)) or
               x_ia     /= signed(to_stdlogicvector(cour.x3)) or
               sw_diode /= to_stdulogic(cour.sw(0)) then
                err_x := err_x + 1;
                if err_x <= 5 then
                    report "Pas " & integer'image(n_pas) & " : etat ou diode different" severity error;
                end if;
            end if;
            n_pas := n_pas + 1;

            exit when not reste;
            cour := suiv;
        end loop;

        report "BILAN : " & integer'image(n_pas) & " pas compares, "
             & integer'image(err_gw) & " erreur(s) sur gw, "
             & integer'image(err_x) & " erreur(s) sur l'etat ou la diode";
        fini <= true;
        wait;
    end process;

end sim;
