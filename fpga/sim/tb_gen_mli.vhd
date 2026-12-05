--------------------------------------------------------------------------------
-- tb_gen_mli.vhd
-- Banc d'essai de gen_mli (branche sur base_temps).
-- A chaque periode MLI, on compte le nombre de pas de 200 ns ou gw = '1'
-- (gw lu au moment de top_200ns, comme le fera le coeur buck) et on le
-- compare au rapport cyclique memorise au debut de la periode.
-- Le rapport demande est change juste apres chaque debut de periode :
-- on verifie ainsi qu'un changement en cours de periode n'agit qu'a la suivante.
-- Valeurs testees : 125, 250, 300 (limite a 250), 1, 249, 0, 60, 200.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity tb_gen_mli is
end tb_gen_mli;

architecture sim of tb_gen_mli is

    constant T_CLK : time := 10 ns;

    signal clk        : std_logic := '0';
    signal resetn     : std_logic := '0';
    signal top_200ns  : std_logic;
    signal top_10us   : std_logic;
    signal top_mli    : std_logic;
    signal cpt_mli    : unsigned(7 downto 0);
    signal rapport_in : unsigned(7 downto 0) := (others => '0');
    signal rapport    : unsigned(7 downto 0);
    signal gw         : std_logic;

    signal fini       : boolean := false;

    type t_liste is array (natural range <>) of natural;
    constant LISTE : t_liste := (125, 250, 255, 1, 249, 0, 60, 200);
    -- Remarque : rapport_in est sur 8 bits (maximum 255) ; 255 joue le role
    -- de la valeur "trop grande" qui doit etre limitee a 250.

begin

    u_base : entity work.base_temps
        port map (clk => clk, resetn => resetn, top_200ns => top_200ns,
                  top_10us => top_10us, top_mli => top_mli, cpt_mli => cpt_mli);

    dut : entity work.gen_mli
        port map (clk => clk, resetn => resetn, top_mli => top_mli,
                  cpt_mli => cpt_mli, rapport_in => rapport_in,
                  rapport => rapport, gw => gw);

    horloge : process
    begin
        while not fini loop
            clk <= '0'; wait for T_CLK / 2;
            clk <= '1'; wait for T_CLK / 2;
        end loop;
        wait;
    end process;

    -- Une nouvelle demande juste apres chaque debut de periode
    stimulus : process
    begin
        resetn <= '0';
        wait for 100 ns;
        wait until rising_edge(clk);
        resetn <= '1';
        for i in LISTE'range loop
            rapport_in <= to_unsigned(LISTE(i), 8);
            wait until rising_edge(clk) and top_mli = '1';
        end loop;
        -- Laisser la derniere valeur s'appliquer pendant une periode complete
        wait until rising_edge(clk) and top_mli = '1';
        wait for 1 us;
        fini <= true;
        wait;
    end process;

    verif : process
        variable compte   : natural := 0;   -- pas ou gw = '1' dans la periode
        variable attendu  : natural := 0;   -- rapport memorise au debut de la periode
        variable n_per    : natural := 0;   -- periodes verifiees
        variable erreurs  : natural := 0;
        variable demande  : natural;
    begin
        wait until rising_edge(clk);

        if fini then
            report "BILAN : " & integer'image(n_per) & " periodes MLI verifiees, "
                 & integer'image(erreurs) & " erreur(s)";
            wait;
        end if;

        if resetn = '1' and top_200ns = '1' then

            if top_mli = '1' then
                -- Fin d'une periode : comparer, sauf pour la toute premiere
                -- (avant le premier top_mli le rapport vaut 0 par construction)
                if compte /= attendu then
                    report "Periode " & integer'image(n_per) & " : gw a 1 pendant "
                         & integer'image(compte) & " pas, attendu "
                         & integer'image(attendu) severity error;
                    erreurs := erreurs + 1;
                end if;
                n_per := n_per + 1;

                -- Debut de la nouvelle periode : rapport memorise maintenant
                demande := to_integer(rapport_in);
                if demande > 250 then
                    attendu := 250;
                else
                    attendu := demande;
                end if;
                compte := 0;

                if to_integer(rapport) /= attendu then
                    report "Sortie rapport incorrecte au debut de periode" severity error;
                    erreurs := erreurs + 1;
                end if;
            end if;

            if gw = '1' then
                compte := compte + 1;
            end if;
        end if;
    end process;

end sim;
