--------------------------------------------------------------------------------
-- tb_buck_coeur.vhd
-- Banc d'essai du coeur buck : comparaison AU BIT PRES avec vecteurs_buck.txt
-- (genere par modele_bit_a_bit.py).
-- Chaque ligne du fichier = un pas de 200 ns :  gw  e  x1  x2  x3  sw
--   gw, e      : entrees a appliquer
--   x1, x2, x3 : etat attendu apres le pas ; sw : diode attendue apres le pas
-- Le banc d'essai cadence un pas tous les 20 coups d'horloge, comme base_temps,
-- et mesure aussi la duree du calcul (nombre de coups entre top et "pret").
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use STD.TEXTIO.ALL;
use work.buck_coeffs_pkg.all;

entity tb_buck_coeur is
    generic (
        FICHIER : string := "C:/PROJET_GEI1093/FPGA_buck/vecteurs_buck.txt"
    );
end tb_buck_coeur;

architecture sim of tb_buck_coeur is

    constant T_CLK         : time     := 10 ns;
    constant N_CLK_PAR_PAS : positive := 20;

    signal clk       : std_logic := '0';
    signal resetn    : std_logic := '0';
    signal top_200ns : std_logic := '0';
    signal gw        : std_logic := '0';
    signal e         : t_etat    := (others => '0');
    signal x_il_neg, x_vc, x_ia : t_etat;
    signal sw_diode  : std_logic;
    signal pret      : std_logic;
    signal fini      : boolean := false;

begin

    dut : entity work.buck_coeur
        port map (clk => clk, resetn => resetn, top_200ns => top_200ns,
                  gw => gw, e => e, x_il_neg => x_il_neg, x_vc => x_vc,
                  x_ia => x_ia, sw_diode => sw_diode, pret => pret);

    horloge : process
    begin
        while not fini loop
            clk <= '0'; wait for T_CLK / 2;
            clk <= '1'; wait for T_CLK / 2;
        end loop;
        wait;
    end process;

    essai : process
        file f           : text open read_mode is FICHIER;
        variable l       : line;
        -- gw et sw sont lus comme des vecteurs d'un seul bit : la lecture d'un
        -- vecteur saute les espaces de la meme facon dans tous les simulateurs.
        variable bv_gw   : bit_vector(0 downto 0);
        variable bv_sw   : bit_vector(0 downto 0);
        variable b_gw    : bit;
        variable b_sw    : bit;
        variable ok      : boolean;
        variable bv_e    : bit_vector(W_ETAT - 1 downto 0);
        variable bv_x1   : bit_vector(W_ETAT - 1 downto 0);
        variable bv_x2   : bit_vector(W_ETAT - 1 downto 0);
        variable bv_x3   : bit_vector(W_ETAT - 1 downto 0);
        variable n_pas   : natural := 0;
        variable erreurs : natural := 0;
        variable lat     : natural;
        variable lat_max : natural := 0;
    begin
        resetn <= '0';
        wait for 100 ns;
        wait until rising_edge(clk);
        resetn <= '1';
        wait until rising_edge(clk);

        while not endfile(f) loop
            readline(f, l);
            read(l, bv_gw, ok);  assert ok report "Lecture de gw impossible" severity failure;
            read(l, bv_e,  ok);  assert ok report "Lecture de e impossible"  severity failure;
            read(l, bv_x1, ok);  assert ok report "Lecture de x1 impossible" severity failure;
            read(l, bv_x2, ok);  assert ok report "Lecture de x2 impossible" severity failure;
            read(l, bv_x3, ok);  assert ok report "Lecture de x3 impossible" severity failure;
            read(l, bv_sw, ok);  assert ok report "Lecture de sw impossible" severity failure;
            b_gw := bv_gw(0);
            b_sw := bv_sw(0);

            -- Appliquer les entrees et donner le top pendant un coup d'horloge
            gw        <= to_stdulogic(b_gw);
            e         <= signed(to_stdlogicvector(bv_e));
            top_200ns <= '1';
            wait until rising_edge(clk);
            top_200ns <= '0';

            -- Attendre la fin du calcul en comptant les coups d'horloge
            lat := 1;
            loop
                wait until rising_edge(clk);
                lat := lat + 1;
                exit when pret = '1';
                if lat > N_CLK_PAR_PAS then
                    report "Pas " & integer'image(n_pas) & " : pas de signal pret" severity failure;
                end if;
            end loop;
            if lat > lat_max then lat_max := lat; end if;

            -- Comparaison au bit pres
            if x_il_neg /= signed(to_stdlogicvector(bv_x1)) or
               x_vc     /= signed(to_stdlogicvector(bv_x2)) or
               x_ia     /= signed(to_stdlogicvector(bv_x3)) or
               sw_diode /= to_stdulogic(b_sw) then
                erreurs := erreurs + 1;
                if erreurs <= 5 then
                    -- Dire quelle grandeur differe
                    if x_il_neg /= signed(to_stdlogicvector(bv_x1)) then
                        report "Ecart au pas " & integer'image(n_pas) & " sur x1 (-iL)" severity error;
                    end if;
                    if x_vc /= signed(to_stdlogicvector(bv_x2)) then
                        report "Ecart au pas " & integer'image(n_pas) & " sur x2 (vC)" severity error;
                    end if;
                    if x_ia /= signed(to_stdlogicvector(bv_x3)) then
                        report "Ecart au pas " & integer'image(n_pas) & " sur x3 (ia)" severity error;
                    end if;
                    if sw_diode /= to_stdulogic(b_sw) then
                        report "Ecart au pas " & integer'image(n_pas) & " sur la diode : obtenu "
                             & std_logic'image(sw_diode) & ", attendu " & bit'image(b_sw) severity error;
                    end if;
                end if;
            end if;
            n_pas := n_pas + 1;

            if n_pas mod 2500 = 0 then
                report integer'image(n_pas) & " pas compares, "
                     & integer'image(erreurs) & " erreur(s)";
            end if;

            -- Completer le pas a 20 coups d'horloge
            for k in lat + 1 to N_CLK_PAR_PAS loop
                wait until rising_edge(clk);
            end loop;
        end loop;

        report "BILAN : " & integer'image(n_pas) & " pas compares au bit pres, "
             & integer'image(erreurs) & " erreur(s), calcul en "
             & integer'image(lat_max) & " coups d'horloge sur "
             & integer'image(N_CLK_PAR_PAS);
        fini <= true;
        wait;
    end process;

end sim;
